// Redirect QuickJS Date to the injected SaiContext clock for reproducible time.
// The native constructor stays in a closure; Date.prototype.constructor points
// to the wrapper so constructor lookups cannot recover the wall clock.
// Reflect.construct preserves subclass prototypes. Explicit constructor
// arguments, Date.parse, Date.UTC, and prototype methods keep native behavior.
// Date() called as a function ignores its arguments, as the native one does.
// Duktape uses DUK_USE_DATE_GET_NOW instead of this shim.
#ifndef X3D_RUNTIME_DETERMINISTIC_DATE_HPP
#define X3D_RUNTIME_DETERMINISTIC_DATE_HPP

namespace x3d::runtime::detail {

// Name of the transient global holding the native clock callback while the shim
// below is evaluated; the backend removes it immediately afterwards.
inline constexpr const char *kClockMsGlobal = "__x3d_clock_ms";

// Redirects the global Date object at the injected clock. `instanceof` still
// holds for both direct and subclass construction, the static methods are copied
// across, and Date.length is 7 and Date.prototype.constructor  Date. Uses
// Reflect.construct/new.target, so it requires an ES6 engine (QuickJS).
inline constexpr const char *kDeterministicDateShim = R"JS(
(function () {
  var RealDate = Date;
  var nowMs = __x3d_clock_ms;
  function X3DDate(a, b, c, d, e, f, g) {
    // Called as a function, Date ignores its arguments and returns the current
    // time as a string (ECMA-262 21.4.2.1), so it must read the injected clock.
    if (new.target === undefined) return new RealDate(nowMs()).toString();
    var args = [];
    for (var i = 0; i < arguments.length; i++) args.push(arguments[i]);
    if (args.length === 0) args.push(nowMs());
    return Reflect.construct(RealDate, args, new.target);
  }
  X3DDate.prototype = RealDate.prototype;
  RealDate.prototype.constructor = X3DDate;
  X3DDate.now = function () { return nowMs(); };
  X3DDate.parse = RealDate.parse;
  X3DDate.UTC = RealDate.UTC;
  Date = X3DDate;
})();
)JS";

} // namespace x3d::runtime::detail

#endif // X3D_RUNTIME_DETERMINISTIC_DATE_HPP
