#include "core/Hook.h"

#include <dirent.h>
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <iomanip>

#include "core/Elf.h"
#include "core/Log.h"
#include "core/Memory.h"

namespace caramel::hook {
namespace {

constexpr std::string_view kTag = "hook";

std::atomic<std::uint32_t> g_freezeAcknowledged{0};
std::atomic<std::uint32_t> g_freezeExpected{0};
std::atomic<bool> g_freezeRelease{false};

extern "C" void freezeHandler(int) {
    g_freezeAcknowledged.fetch_add(1, std::memory_order_acq_rel);
    while (!g_freezeRelease.load(std::memory_order_acquire)) {
#if defined(__aarch64__)
        asm volatile("yield" ::: "memory");
#elif defined(__arm__)
        asm volatile("nop" ::: "memory");
#else
        asm volatile("pause" ::: "memory");
#endif
    }
}

std::vector<pid_t> otherThreads() {
    std::vector<pid_t> threads;
    DIR* dir = opendir("/proc/self/task");
    if (dir == nullptr) {
        return threads;
    }
    const pid_t self = static_cast<pid_t>(syscall(SYS_gettid));
    while (dirent* entry = readdir(dir)) {
        if (entry->d_name[0] == '.') continue;
        char* end = nullptr;
        const long value = std::strtol(entry->d_name, &end, 10);
        if (end == nullptr || *end != '\0' || value <= 0) continue;
        const auto tid = static_cast<pid_t>(value);
        if (tid != self) threads.push_back(tid);
    }
    closedir(dir);
    return threads;
}

}  // namespace

// ---------------------------------------------------------------------------
// VtableHook
// ---------------------------------------------------------------------------
VtableHook::~VtableHook() { remove(); }

bool VtableHook::install(void* object, std::size_t slotIndex, void* detour, void** original) {
    if (object == nullptr || detour == nullptr) {
        return false;
    }
    std::uintptr_t vtable = 0;
    if (!mem::read(reinterpret_cast<std::uintptr_t>(object), &vtable, sizeof(vtable)) ||
        vtable == 0) {
        log::error(kTag, "vtable read failed");
        return false;
    }
    return installAt(vtable, slotIndex, detour, original);
}

bool VtableHook::installAt(std::uintptr_t vtable, std::size_t slotIndex, void* detour,
                           void** original) {
    remove();
    if (vtable == 0 || detour == nullptr) {
        return false;
    }
    auto* slot = reinterpret_cast<std::uintptr_t*>(vtable + slotIndex * sizeof(std::uintptr_t));
    std::uintptr_t previous = 0;
    if (!mem::read(reinterpret_cast<std::uintptr_t>(slot), &previous, sizeof(previous))) {
        log::errorf(kTag, "cannot read vtable slot ", slotIndex);
        return false;
    }
    if (previous == reinterpret_cast<std::uintptr_t>(detour)) {
        return false;  // already ours; avoid a double install
    }
    if (!mem::write(reinterpret_cast<std::uintptr_t>(slot), &detour, sizeof(detour))) {
        log::errorf(kTag, "cannot patch vtable slot ", slotIndex);
        return false;
    }
    slot_ = slot;
    original_ = reinterpret_cast<void*>(previous);
    if (original != nullptr) {
        *original = original_;
    }
    return true;
}

void VtableHook::remove() {
    if (slot_ == nullptr) {
        return;
    }
    const auto original = reinterpret_cast<std::uintptr_t>(original_);
    mem::write(reinterpret_cast<std::uintptr_t>(slot_), &original, sizeof(original));
    slot_ = nullptr;
    original_ = nullptr;
}

// ---------------------------------------------------------------------------
// GotHook
// ---------------------------------------------------------------------------
GotHook::~GotHook() { remove(); }

bool GotHook::install(const elf::ElfView& view, std::string_view symbol, void* detour,
                      void** original) {
    remove();
    if (detour == nullptr || symbol.empty()) {
        return false;
    }
    for (const auto& relocation : view.jumpSlots()) {
        if (relocation.name != symbol) {
            continue;
        }
        auto* slot = reinterpret_cast<std::uintptr_t*>(relocation.slot);
        std::uintptr_t previous = 0;
        if (!mem::read(relocation.slot, &previous, sizeof(previous))) {
            continue;
        }
        if (!mem::write(relocation.slot, &detour, sizeof(detour))) {
            log::errorf(kTag, "cannot patch GOT slot for ", symbol);
            return false;
        }
        slot_ = slot;
        original_ = reinterpret_cast<void*>(previous);
        if (original != nullptr) {
            *original = original_;
        }
        log::infof(kTag, "GOT hook installed for ", symbol);
        return true;
    }
    return false;
}

void GotHook::remove() {
    if (slot_ == nullptr) {
        return;
    }
    const auto original = reinterpret_cast<std::uintptr_t>(original_);
    mem::write(reinterpret_cast<std::uintptr_t>(slot_), &original, sizeof(original));
    slot_ = nullptr;
    original_ = nullptr;
}

// ---------------------------------------------------------------------------
// InlineHook
// ---------------------------------------------------------------------------
namespace {

constexpr std::size_t kPatchInstructions = 4;
constexpr std::size_t kPatchBytes = kPatchInstructions * sizeof(std::uint32_t);
constexpr std::size_t kTrampolineBytes = 64;
constexpr std::size_t kStubBytes = 24;

#if defined(__aarch64__)
bool isPcRelative(std::uint32_t instruction) {
    // ADR / ADRP
    if ((instruction & 0x1F000000U) == 0x10000000U) return true;
    // B / BL
    if ((instruction & 0x7C000000U) == 0x14000000U) return true;
    // CBZ / CBNZ
    if ((instruction & 0x7E000000U) == 0x34000000U) return true;
    // TBZ / TBNZ
    if ((instruction & 0x7E000000U) == 0x36000000U) return true;
    // LDR literal (integer / SIMD / SW / PRFM)
    const std::uint32_t loadLiteral = instruction & 0x3B000000U;
    if (loadLiteral == 0x18000000U || loadLiteral == 0x1C000000U ||
        loadLiteral == 0x98000000U || loadLiteral == 0xD8000000U) {
        return true;
    }
    return false;
}
#endif

}  // namespace

bool InlineHook::prologueIsRelocatable(const std::uint32_t* code, std::size_t count,
                                       std::string* reason) {
#if !defined(__aarch64__)
    (void)code;
    (void)count;
    if (reason) *reason = "inline hooks are implemented for arm64 only";
    return false;
#else
    if (code == nullptr) {
        if (reason) *reason = "null code";
        return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (isPcRelative(code[i])) {
            if (reason) {
                *reason = "PC-relative instruction at index " + std::to_string(i);
            }
            return false;
        }
    }
    (void)reason;
    return true;
#endif
}

InlineHook::~InlineHook() { remove(); }

bool InlineHook::install(void* target, void* detour, void** original) {
    remove();
    refusal_.clear();
#if !defined(__aarch64__)
    (void)target;
    (void)detour;
    (void)original;
    refusal_ = "inline hooks are implemented for arm64 only";
    return false;
#else
    if (target == nullptr || detour == nullptr) {
        refusal_ = "null target or detour";
        return false;
    }
    std::uint32_t prologue[kPatchInstructions]{};
    if (!mem::read(reinterpret_cast<std::uintptr_t>(target), prologue, sizeof(prologue))) {
        refusal_ = "cannot read prologue";
        return false;
    }
    if (!prologueIsRelocatable(prologue, kPatchInstructions, &refusal_)) {
        return false;
    }

    auto* trampoline = static_cast<std::uint8_t*>(mem::allocateExecutable(kTrampolineBytes));
    if (trampoline == nullptr) {
        refusal_ = "no executable memory";
        return false;
    }

    std::memcpy(trampoline, prologue, kPatchBytes);
    auto* cursor = reinterpret_cast<std::uint32_t*>(trampoline + kPatchBytes);
    // ldr x17, #8 (imm19=2 -> PC+8) ; br x17 ; .quad resume
    cursor[0] = 0x58000051U;
    cursor[1] = 0xD61F0220U;
    const auto resume = reinterpret_cast<std::uintptr_t>(target) + kPatchBytes;
    std::memcpy(cursor + 2, &resume, sizeof(resume));

    if (!mem::makeExecutable(trampoline, kTrampolineBytes)) {
        mem::freeExecutable(trampoline, kTrampolineBytes);
        refusal_ = "cannot make trampoline executable";
        return false;
    }

    // Replace ONE instruction, not two. A 16-byte entry patch is two stores and
    // a thread can execute the first while the second is still the old word - a
    // branch into nowhere. That is what killed the 1.26.60 instance within
    // seconds, three builds running, with the detour never entered once. A single
    // aligned 4-byte store is atomic on arm64, so the entry is either the original
    // instruction or a branch, never a mix.
    //
    //   entry:  b stub                 (4 bytes, atomic)
    //   stub:   <original instr 0>
    //           ldr x17, #8
    //           br  x17
    //           .quad entry + 4
    auto* stub = static_cast<std::uint8_t*>(
        mem::allocateNear(reinterpret_cast<std::uintptr_t>(target), kStubBytes));
    if (stub == nullptr) {
        // libminecraftpe.so is ~330 MB of address space, so +-120 MiB of a code
        // address is nearly always inside the module and there is no page to
        // take. Fall back to an in-place veneer, written in the order that makes
        // it safe: the literal first, where nothing can reach it yet, then both
        // instructions in ONE aligned 8-byte store, which is atomic on arm64.
        const auto entryAddress = reinterpret_cast<std::uintptr_t>(target);
        const auto detourWord = reinterpret_cast<std::uintptr_t>(detour);
        if (!mem::write(entryAddress + 8, &detourWord, sizeof(detourWord))) {
            mem::freeExecutable(trampoline, kTrampolineBytes);
            refusal_ = "cannot write the veneer literal";
            return false;
        }
        __builtin___clear_cache(reinterpret_cast<char*>(target),
                                reinterpret_cast<char*>(target) + kPatchBytes);
        const std::uint64_t veneer = 0xD61F022058000051ULL;  // br x17 ; ldr x17, #8 (imm19=2)
        if (!mem::write(entryAddress, &veneer, sizeof(veneer))) {
            mem::freeExecutable(trampoline, kTrampolineBytes);
            refusal_ = "cannot write the veneer";
            return false;
        }
        __builtin___clear_cache(reinterpret_cast<char*>(target),
                                reinterpret_cast<char*>(target) + kPatchBytes);
        log::warnf(kTag, "no page within branch reach; using an in-place veneer at 0x",
                   std::hex, entryAddress);
        target_ = target;
        trampoline_ = trampoline;
        trampolineSize_ = kTrampolineBytes;
        if (original != nullptr) {
            *original = trampoline;
        }
        return true;
    }
    const auto entry = reinterpret_cast<std::uintptr_t>(target);
    const auto stubAddress = reinterpret_cast<std::uintptr_t>(stub);
    const auto displacement = static_cast<std::int64_t>(stubAddress) -
                              static_cast<std::int64_t>(entry);
    if (displacement % 4 != 0 || displacement < -(120LL << 20) || displacement > (120LL << 20)) {
        mem::freeExecutable(stub, kStubBytes);
        mem::freeExecutable(trampoline, kTrampolineBytes);
        refusal_ = "stub is out of branch range";
        return false;
    }
    std::memcpy(stub, prologue, sizeof(std::uint32_t));
    auto* stubWords = reinterpret_cast<std::uint32_t*>(stub + sizeof(std::uint32_t));
    stubWords[0] = 0x58000051U;
    stubWords[1] = 0xD61F0220U;
    const auto stubResume = entry + sizeof(std::uint32_t);
    std::memcpy(stub + 12, &stubResume, sizeof(stubResume));

    const auto branch = 0x14000000U |
                        (static_cast<std::uint32_t>(displacement >> 2) & 0x03FFFFFFU);
    if (!mem::write(entry, &branch, sizeof(branch))) {
        mem::freeExecutable(stub, kStubBytes);
        mem::freeExecutable(trampoline, kTrampolineBytes);
        refusal_ = "cannot patch entry";
        return false;
    }
    __builtin___clear_cache(reinterpret_cast<char*>(stub),
                            reinterpret_cast<char*>(stub) + kStubBytes);
    __builtin___clear_cache(reinterpret_cast<char*>(target),
                            reinterpret_cast<char*>(target) + kPatchBytes);

    stub_ = stub;
    target_ = target;
    trampoline_ = trampoline;
    trampolineSize_ = kTrampolineBytes;
    if (original != nullptr) {
        *original = trampoline;
    }
    return true;
#endif
}

void InlineHook::remove() {
    if (target_ == nullptr) {
        return;
    }
#if defined(__aarch64__)
    // Only one instruction was replaced, so restoring it is one atomic store and
    // needs no freeze.
    if (trampoline_ != nullptr) {
        std::uint32_t original = 0;
        std::memcpy(&original, trampoline_, sizeof(original));
        mem::write(reinterpret_cast<std::uintptr_t>(target_), &original, sizeof(original));
        __builtin___clear_cache(reinterpret_cast<char*>(target_),
                                reinterpret_cast<char*>(target_) + kPatchBytes);
    }
#endif
    if (stub_ != nullptr) {
        mem::freeExecutable(stub_, kStubBytes);
    }
    if (trampoline_ != nullptr) {
        mem::freeExecutable(trampoline_, trampolineSize_);
    }
    target_ = nullptr;
    trampoline_ = nullptr;
    trampolineSize_ = 0;
    stub_ = nullptr;
}

// ---------------------------------------------------------------------------
// ThreadFreeze
// ---------------------------------------------------------------------------
ThreadFreeze::ThreadFreeze() {
    const auto threads = otherThreads();
    if (threads.empty()) {
        frozen_ = true;
        return;
    }

    struct sigaction action {};
    action.sa_handler = &freezeHandler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    struct sigaction previous {};
    if (sigaction(SIGUSR1, &action, &previous) != 0) {
        log::warnf(kTag, "sigaction failed: ", std::strerror(errno));
        return;
    }
    if (previous.sa_handler != SIG_DFL && previous.sa_handler != SIG_IGN) {
        // Something else already owned this signal; give it back when done.
        previous_ = reinterpret_cast<void*>(previous.sa_handler);
        replaced_ = true;
    }

    g_freezeAcknowledged.store(0, std::memory_order_release);
    g_freezeRelease.store(false, std::memory_order_release);
    g_freezeExpected.store(static_cast<std::uint32_t>(threads.size()),
                           std::memory_order_release);

    // tgkill takes the thread group id, which is the pid. Using the calling
    // thread's tid here made every tgkill fail with ESRCH when the mod loaded
    // off the main thread.
    const pid_t self = getpid();
    int failures = 0;
    int lastError = 0;
    for (pid_t tid : threads) {
        if (syscall(SYS_tgkill, self, tid, SIGUSR1) != 0) {
            ++failures;
            lastError = errno;
        }
    }
    if (failures > 0) {
        log::warnf(kTag, "tgkill failed for ", failures, "/", threads.size(), " threads: ",
                   std::strerror(lastError));
    }

    // 50 ms is generous for a signal round trip and short enough that a stuck
    // thread cannot hang startup.
    constexpr int kTimeoutMicros = 50 * 1000;
    constexpr int kStepMicros = 200;
    int waited = 0;
    while (g_freezeAcknowledged.load(std::memory_order_acquire) < threads.size() &&
           waited < kTimeoutMicros) {
        usleep(kStepMicros);
        waited += kStepMicros;
    }

    stopped_ = g_freezeAcknowledged.load(std::memory_order_acquire);
    frozen_ = stopped_ >= threads.size();
    if (!frozen_) {
        g_freezeRelease.store(true, std::memory_order_release);
        log::warnf(kTag, "thread freeze timed out (", stopped_, "/", threads.size(), ")");
    }
}

ThreadFreeze::~ThreadFreeze() {
    g_freezeRelease.store(true, std::memory_order_release);
    struct sigaction restore {};
    if (replaced_) {
        restore.sa_handler = reinterpret_cast<void (*)(int)>(previous_);
        sigemptyset(&restore.sa_mask);
        sigaction(SIGUSR1, &restore, nullptr);
        return;
    }
    restore.sa_handler = SIG_DFL;
    sigemptyset(&restore.sa_mask);
    sigaction(SIGUSR1, &restore, nullptr);
}

}  // namespace caramel::hook
