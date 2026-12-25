// The Swift host: the C API through the installed Clang module, no wrapper.
import CX3D
import Foundation

func check(_ status: x3d_status) {
    guard status == X3D_OK else {
        FileHandle.standardError.write(Data((String(cString: x3d_last_error()) + "\n").utf8))
        exit(1)
    }
}

let directory = CommandLine.arguments[1] + "/"
let world = [UInt8](FileManager.default.contents(atPath: directory + "world.x3d")!)

// A C callback captures nothing, so the directory arrives as its user pointer.
let serve: x3d_resource_handler = { user, url, kind, reply in
    let name = String(cString: url!).split(separator: "/").last!
    let path = String(cString: user!.assumingMemoryBound(to: CChar.self)) + name
    guard kind == X3D_RESOURCE_KIND_INLINE, let data = FileManager.default.contents(atPath: path) else {
        return x3d_resource_status(X3D_RESOURCE_STATUS_FAILED)
    }
    let bytes = [UInt8](data)
    let status = x3d_resource_reply_data(reply, bytes, bytes.count)
    return x3d_resource_status(status == X3D_OK ? X3D_RESOURCE_STATUS_READY : X3D_RESOURCE_STATUS_FAILED)
}

var info = x3d_build_info()
check(x3d_get_build_info(&info, MemoryLayout<x3d_build_info>.size))
print("abi \(info.abi_major).\(info.abi_minor)")

var document: OpaquePointer?
var session: OpaquePointer?
directory.withCString { user in
    var load = x3d_load_options()
    load.struct_size = UInt32(MemoryLayout<x3d_load_options>.size)
    load.resource_handler = serve
    load.resource_user = UnsafeMutableRawPointer(mutating: user)
    check(x3d_doc_load_memory(world, world.count, &load, &document))
    var options = x3d_session_options()
    options.struct_size = UInt32(MemoryLayout<x3d_session_options>.size)
    options.scripts = 1
    check(x3d_session_create(&document, &options, &session))
}
check(x3d_session_tick(session, 0))
check(x3d_session_tick(session, 1))
var delta: OpaquePointer?
check(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta))
x3d_delta_free(delta)

var ids = [UInt32](repeating: 0, count: 16)
var count = 0
check(x3d_session_item_order(session, &ids, ids.count, &count))
for id in ids[..<count] {
    var at = [Float](repeating: 0, count: 16)
    check(x3d_session_item_transform(session, id, &at))
    var mesh: OpaquePointer?
    var data = x3d_mesh_data()
    check(x3d_session_item_mesh(session, id, &mesh))
    check(x3d_mesh_view(mesh, &data, MemoryLayout<x3d_mesh_data>.size))
    let place = at[12...14].map { String(format: "%.2f", $0) }.joined(separator: " ")
    print("\(data.vertex_count) vertices at \(place)")
    x3d_mesh_free(mesh)
}
check(x3d_session_destroy(session))

if x3d_doc_load_memory(Array("<X3D".utf8), 4, nil, &document) == X3D_ERR_PARSE, x3d_last_error()[0] != 0 {
    print("broken world refused")
}
x3d_doc_free(document)
