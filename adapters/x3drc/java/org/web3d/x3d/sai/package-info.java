/**
 * The Java binding of the X3D Scene Access Interface for Script nodes (ISO/IEC 19777-2), as the
 * x3d-cpp Java Script host provides it. The names and signatures are those of Xj3D's package.
 *
 * <p>Start at {@link org.web3d.x3d.sai.X3DScriptImplementation}, the interface a Script class
 * implements. {@link org.web3d.x3d.sai.X3DField} describes reading, writing and listening to
 * fields, and {@link org.web3d.x3d.sai.Browser} reaches the rest of the scene.
 *
 * <p>Call the SAI only from the methods the host calls, on the thread that called them; any other
 * call throws {@link org.web3d.x3d.sai.InvalidOperationTimingException}.
 */
package org.web3d.x3d.sai;
