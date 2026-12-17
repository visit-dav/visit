# Build Third party libraries for VisIt with CMake on Windows

CMake ExternalProject build system for VisIt's third party library dependencies.

Designed for Windows and Visual Studio.

##  How to use

The basic usage is to open a Visual Studio enabled terminal window, then issue the CMake commands for building:

Tell CMake where the source and build dirs are:

```
cmake -S /path/to/CMakeLists.txt -B Build
```

`-S` is used to specify the Source location, the place where this Build system's CMakeLists.txt lives.

`-B` is used to specify the location of the Build.
If not wanting it to be a subdir from the current location, specify a full path.
This is the location where everything will be downloaded and compiled.


Tell CMake to perform the build:

```
cmake --build Build --config Release
```

Because this build system uses CMake's `ExternalProject_Add`, there is no need to issue an install command.
The build and install commands happen together.

The installation directory by default will be peer to the build directory, so if build is /path1/to/build, the install will be /path1/to/INSTALL.
The installation location can be changed by passing arguments (described below) to the first command.

### Command line options

The following options can be passed on the command line:

    visit_install_root  Directory where you want the libraries to be installed
                        Default: peer to BUILD directory
                        -Dvisit_install_root:PATH=/path/to/install

    visit_patch_command Full path to patch command.
                        Default: C:/Program Files/Git/user/bin/patch.exe
                        -Dvisit_patch_command:FILEPATH=/path/to/patch.exe

    VISIT_VERSION       VisIt release version from which to download the
                        third-party tarballs.
                        Default: 3.6.0
                        -DVISIT_VERSION:STRING=3.7.0

    VISIT_TARBALL_DIR   Local directory containing the third-party source
                        archives. When set, all enabled libraries and Python
                        packages use this directory instead of downloading.
                        Archive filenames must match those expected by the
                        package modules.
                        Default: unset
                        -DVISIT_TARBALL_DIR:PATH=C:/path/to/tarballs

    BUILD_OPTIONAL      Build all optional libraries. Required libraries are
                        built by default regardless of this setting.
                        Default: OFF
                        -DBUILD_OPTIONAL:BOOL=ON

    ENABLE_XXX          Control a specific library, where XXX is its
                        capitalized name. Required library options are Boolean.
                        Optional library options accept AUTO, ON, or OFF; AUTO
                        follows BUILD_OPTIONAL on every CMake configure.
                        -DENABLE_VTK:BOOL=OFF
                        -DENABLE_CONDUIT:STRING=ON

     VISIT_LOGGING      If ON, enable logging of all steps (download, verify, patch, configure build, install) for each library being built.
                        The logs are library-specific and are written to that library's subdirectory in the build.
                        The logs can be helpful when there are issues with a library.




### PATH environment variable requirements

Paths to the following executables must be part of your PATH environment varaiable:
* CMake (for python module installation)
* Ninja (for qt)
* nasm  (for openssl (needed by qt))
* perl  (for openssl (needed by qt))

### Required Libraries

Required libraries are enabled by default. Each can be disabled with its
individual `ENABLE_XXX` option.

* JPEG
* OPENSSL
* PNG
* PYTHON
* QT
* TIFF
* VTK
* ZLIB

### Optional Libraries

Optional libraries default to `AUTO` and therefore follow `BUILD_OPTIONAL`,
including when an existing build directory is reconfigured. Enable all of them
with `-DBUILD_OPTIONAL:BOOL=ON`, or use `ON` or `OFF` for an individual
`ENABLE_XXX` option to override the group setting.

Build directories configured by an older version of this build system may
have cached Boolean `ENABLE_XXX` values. Those values remain explicit
overrides. Remove a cached value to adopt the new `AUTO` behavior, for example:

```
cmake -S /path/to/TPBuildsCMake -B Build -U ENABLE_CONDUIT
```

* ADIOS2
* ANARI
* BLOSC2
* CFITSIO
* CGNS
* CONDUIT
* GDAL
* HDF5
* H5PART
* ICET
* MFEM
* MILI
* NETCDF
* OPENEXR
* OSPRAY
* QWT
* SILO
* VTKM
* XDMF

### To use the generated libraries when building VisIt.

A config-site file is generated as part of the build process and it can be used when building VisIt.
It is placed in the build directory, and has the name `<host>.cmake` where `<host>` is your system name.
Just add `-DVISIT_CONFIG_SITE:FILEPATH=/path/to/build/<host>.cmake` to the command line when configuring VisIt with CMake.
If the chosen INSTALL location is the standard location within `visit-deps/windowsbuild/MSVC2022`, then this command-line option can be skipped as the standard `windows.cmake` config-site file within VisIt should suffice.

## Caveats

This build system does not currently allow linking to system installed versions of the libraries.

All libraries are installed to subdirectories of a common installation directory.
If any library is determined to already exist in the installation directory, it will not be re-built.
This allows for updating specific libraries without necessarily needing to rebuild any libraries it depends upon.

### Dependency validation

Package dependencies are validated while CMake configures the build. A dependency
is accepted only when its package-specific header and library checks find an
installation below `visit_install_root`, or when its `ExternalProject` target was
created earlier in the current build. System-installed libraries are not accepted.

Dependency and feature conditions follow the corresponding `build_visit`
modules. The Windows build adds explicit dependencies for libraries that
`build_visit` can obtain from the Linux or macOS system, including JPEG, PNG,
TIFF, ZLIB, and OpenSSL. It also requires the managed Python installation for
ANARI instead of relying on a system Python.

If an enabled package has an unavailable dependency, configuration stops with a
message that distinguishes a disabled or missing dependency from an incorrect
package include order. For example, Python requires JPEG, ZLIB, and TIFF for
Pillow support. Each must either be enabled in the current build or already be
installed below `visit_install_root`.

The dependency resolver tests can be run without downloading or building any
third-party package:

```
cmake -S /path/to/TPBuildsCMake/tests -B dependency-tests
ctest --test-dir dependency-tests --output-on-failure
```

The build options for each library were chosen with the specific purpose of being used for VisIt on Windows.

##  Updating

These modules should be updated whenever build_visit modules are updated.
The same version of libraries should be used whenever possible.
Only generic patches are needed, not patches specific to Linux or Macos.
When updating any library that has other libraries depend on (like hdf5-> silo), the other libraries' build should be tested along with the library being updated.
