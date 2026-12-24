# What the scripts here need from the system. Sourced.
# The oldest macOS that x3d_c supports, as in .cargo/config.toml.
export MACOSX_DEPLOYMENT_TARGET=13.3
if [[ ${OS:-} == Windows_NT ]]; then
  compiler=$(command -v cl.exe) || { echo "run this at a Visual Studio developer prompt" >&2; exit 1; }
  # Git Bash has a link.exe of its own, which rustc would take.
  PATH=$(dirname "$compiler"):$PATH
  # Python reads and writes files in the system's code page otherwise.
  export CC=cl CXX=cl PYTHONUTF8=1
fi
