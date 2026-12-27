// Private to the manual benchmark's copy of QuickJsBackend.cpp.
bool installPackedOutput(JSContext *ctx, CtxState &state) {
  // Capture intrinsics before an author field or the program can shadow them.
  constexpr char getter[] =
      "Object.getOwnPropertyDescriptor(ArrayBuffer.prototype, 'resizable').get";
  state.resizable =
      JS_Eval(ctx, getter, sizeof(getter) - 1, "<packed>", JS_EVAL_TYPE_GLOBAL);
  if (!JS_IsFunction(ctx, state.resizable)) {
    logException(ctx, "packed MFVec3f setup");
    return false;
  }
  // JS_IsArrayBuffer excludes SharedArrayBuffer. Reject a bare one as well.
  JsValue shared(ctx,
                 JS_NewArrayBuffer(ctx, nullptr, 0, nullptr, nullptr, true));
  if (shared.isException()) {
    logException(ctx, "packed MFVec3f setup");
    return false;
  }
  state.sharedBuffer = JS_GetClassID(shared.get());
  return true;
}

// Only the optional outputOnly path calls this. Never consult script-visible
// length, byteOffset or buffer properties, or retain a pointer after readback.
MFVec3f packedOutput(JSContext *ctx, JSValueConst view,
                     JSValueConst resizable) {
  if (JS_GetTypedArrayType(view) != JS_TYPED_ARRAY_FLOAT32) {
    JS_ThrowTypeError(ctx, "packed MFVec3f requires a Float32Array");
    return {};
  }
  std::size_t offset = 0, bytes = 0;
  JsValue buffer(ctx,
                 JS_GetTypedArrayBuffer(ctx, view, &offset, &bytes, nullptr));
  if (buffer.isException())
    return {}; // detached or out of bounds
  if (!JS_IsArrayBuffer(buffer.get())) {
    JS_ThrowTypeError(ctx, "packed MFVec3f cannot use shared memory");
    return {};
  }
  // QuickJS reports the initial length for length-tracking views after resize.
  JsValue variable(ctx, JS_Call(ctx, resizable, buffer.get(), 0, nullptr));
  if (variable.isException())
    return {};
  if (JS_ToBool(ctx, variable.get())) {
    JS_ThrowTypeError(ctx, "packed MFVec3f requires a fixed buffer");
    return {};
  }
  static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
  constexpr std::size_t stride = 3 * sizeof(float);
  std::size_t size = 0;
  const auto *data = JS_GetArrayBuffer(ctx, &size, buffer.get());
  if (JS_HasException(ctx))
    return {};
  if (offset > size || bytes > size - offset || bytes % stride != 0 ||
      bytes / stride > ScriptEngine::kMaxMFLength || (bytes && !data)) {
    JS_ThrowRangeError(ctx, "invalid packed MFVec3f extent");
    return {};
  }
  MFVec3f result;
  result.reserve(bytes / stride);
  for (std::size_t i = 0; i < bytes; i += stride) {
    float xyz[3];
    std::memcpy(xyz, data + offset + i, stride);
    if (!std::isfinite(xyz[0]) || !std::isfinite(xyz[1]) ||
        !std::isfinite(xyz[2])) {
      JS_ThrowRangeError(ctx, "non-finite packed MFVec3f component");
      return {};
    }
    result.push_back({xyz[0], xyz[1], xyz[2]});
  }
  return result;
}
