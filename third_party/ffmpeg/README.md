# FFmpeg headers

Public headers of [FFmpeg](https://ffmpeg.org) 9.0.2, unchanged, except `libavutil/avconfig.h`, which FFmpeg makes when it
is configured. They are under the GNU LGPL 2.1 or later, see `COPYING.LGPLv2.1`.

The libraries themselves come with Qt Multimedia, and the program uses that copy. Qt installs neither headers nor import
libraries for them. On Windows the import libraries are made from the lists of functions in the `.def` files. A function
that is used for the first time has to be added there.

The major version of the headers must be the same as that of the libraries. When Qt moves to another one, replace the
headers and the numbers in `CMakeLists.txt`.
