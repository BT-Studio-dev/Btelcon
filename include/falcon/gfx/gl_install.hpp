#pragma once

// Puts a function of a GL emulation (src/d3d9/) into a gl:: pointer. The pointers use the system's GL calling convention, which in a
// 32-bit Windows program (the Windows 2000 build) is not the one of an ordinary C++ function: there the function is reached through a
// small wrapper of the right kind. Everywhere else the two are the same and it is stored as it is.

#include "falcon/gfx/gl.hpp"

#include <type_traits>

namespace falcon::gl {

template <auto Function>
struct SystemCall;
template <class Result, class... Args, Result (*Function)(Args...)>
struct SystemCall<Function> {
    static Result APIENTRY call(Args... args) { return Function(args...); }
};

template <auto Function, class Pointer>
void install(Pointer& slot) {
    if constexpr (std::is_convertible_v<decltype(Function), Pointer>) {
        slot = Function;
    } else {
        slot = &SystemCall<Function>::call;
    }
}

}  // namespace falcon::gl
