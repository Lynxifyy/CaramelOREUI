#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace caramel::elf {
class ElfView;
}

namespace caramel::hook {

/// Replaces one virtual slot of one object. The vtable itself is not modified
/// (two instances of a class would otherwise share the detour), so a detour can
/// be scoped to a single live object. The store is a naturally aligned pointer
/// write, which is atomic on every ABI we support.
class VtableHook {
public:
    VtableHook() = default;
    ~VtableHook();
    VtableHook(const VtableHook&) = delete;
    VtableHook& operator=(const VtableHook&) = delete;

    bool install(void* object, std::size_t slotIndex, void* detour, void** original);
    bool installAt(std::uintptr_t vtable, std::size_t slotIndex, void* detour, void** original);
    void remove();

    [[nodiscard]] bool installed() const noexcept { return slot_ != nullptr; }
    [[nodiscard]] void* original() const noexcept { return original_; }

private:
    std::uintptr_t* slot_{nullptr};
    void* original_{nullptr};
};

/// Patches a PLT entry of a mapped library so an imported function
/// (`eglSwapBuffers`) is redirected without touching executable code.
class GotHook {
public:
    GotHook() = default;
    ~GotHook();
    GotHook(const GotHook&) = delete;
    GotHook& operator=(const GotHook&) = delete;

    bool install(const elf::ElfView& view, std::string_view symbol, void* detour,
                 void** original);
    void remove();

    [[nodiscard]] bool installed() const noexcept { return slot_ != nullptr; }
    [[nodiscard]] void* original() const noexcept { return original_; }

private:
    std::uintptr_t* slot_{nullptr};
    void* original_{nullptr};
};

/// In-place trampoline hook for non-virtual functions. Only prologues that can
/// be copied verbatim are accepted: a PC-relative instruction in the first four
/// instructions makes the hook refuse, and the caller falls back to another
/// mechanism. A refused hook is a no-op, never a half-written patch.
class InlineHook {
public:
    InlineHook() = default;
    ~InlineHook();
    InlineHook(const InlineHook&) = delete;
    InlineHook& operator=(const InlineHook&) = delete;

    bool install(void* target, void* detour, void** original);
    void remove();

    [[nodiscard]] bool installed() const noexcept { return target_ != nullptr; }
    [[nodiscard]] const std::string& refusal() const noexcept { return refusal_; }

    /// True when the first @p count instructions at @p code can be relocated by
    /// a plain copy. Exposed for tests and for choosing between hook strategies.
    static bool prologueIsRelocatable(const std::uint32_t* code, std::size_t count,
                                      std::string* reason = nullptr);

private:
    void* target_{nullptr};
    void* trampoline_{nullptr};
    /// The in-range stub the entry branches to. Holds the replaced instruction,
    /// so the original can be restored without consulting anything else.
    void* stub_{nullptr};
    std::size_t trampolineSize_{0};
    std::string refusal_;
};

/// Stops every other thread in the process while a multi-instruction patch is
/// written. Uses a private real-time-safe signal handler; if a thread cannot be
/// stopped within the timeout the freeze reports failure and the caller must not
/// patch. Never used for single-pointer (vtable/GOT) patches.
class ThreadFreeze {
public:
    ThreadFreeze();
    ~ThreadFreeze();
    ThreadFreeze(const ThreadFreeze&) = delete;
    ThreadFreeze& operator=(const ThreadFreeze&) = delete;

    [[nodiscard]] bool frozen() const noexcept { return frozen_; }
    [[nodiscard]] std::size_t stoppedThreads() const noexcept { return stopped_; }

private:
    bool frozen_{false};
    std::size_t stopped_{0};
    /// The handler that was installed before this freeze. Leaving ours in place
    /// would make any later SIGUSR1 - a profiler, the runtime - spin forever.
    void* previous_{nullptr};
    bool replaced_{false};
};

/// The detour type used by the OreUI suppression: `bool (*)()` predicates are
/// stored by value, so the trampoline must be able to call back into C++.
using BoolPredicate = bool (*)();

}  // namespace caramel::hook
