### Added

- Every public member of the Java Script API (`org.web3d.x3d.sai`) has a Javadoc comment. The
  `x3drc_java_docs` target writes the pages to `build/x3drc-javadoc/`.
- `examples/java_script/`: a Java Script that makes nodes and adds them to the scene.
- [Run Java Scripts](docs/wiki/how-to/run-java-scripts.md) says what each error message means.

### Changed

- Messages from Script hosts name the Script by its DEF name. A Java failure gives the source line
  in the Script's code and the cause, and a class the host cannot make says what to change.
- When no `url` entry of a Script loads, its log marks the entries no engine in the host runs, such
  as a `.class` file without `--java`.

### Fixed

- In Java, `getNamedNode` throws `InvalidNodeException` for an unknown name, as ISO/IEC 19777-2
  says; it threw `InvalidFieldException`. `getBrowserProperties` reports `PROTOTYPE_CREATE` true.
- A Java Script that failed to load no longer logs a second error about an unknown script.
