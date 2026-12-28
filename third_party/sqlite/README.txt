SQLite, the database engine behind the plugin's own memory (src/store)
======================================================================

Version   3.55.0, released 2026-12-07 (the latest release on 2026-12-26)
From      https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip, fetched 2026-12-26
SHA3-256  of the zip, as published on https://www.sqlite.org/download.html, checked:
            d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
          of sqlite3.c, as published on https://www.sqlite.org/changes.html, checked:
            0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156
Files     sqlite3.c and sqlite3.h, unchanged. The zip's other two (the command-line shell and
          the header for extensions) are not needed.
Licence   public domain: https://www.sqlite.org/copyright.html. Nothing has to accompany a release.

Check the copy that is here:
  python -c "import hashlib; print(hashlib.sha3_256(open('sqlite3.c','rb').read()).hexdigest())"

A newer version: take the new zip, check its hash, replace the two files, change this text and the
version number in tests/test_store.cpp, and run the unit tests. Do not go below 3.54.1: it fixed a
buffer overflow that only 32-bit builds had, and this is one.


How it is compiled (CMakeLists.txt, target sqlite3)
---------------------------------------------------

As C, for Win32 x86 with the static runtime (/MT) and the optimisation of everything else, at
warning level 3, where it gives none. Nothing of it is exported from TradeView.dll, and nobody but
src/store/db.cpp includes sqlite3.h (the tests do too, to look into files and to make writes fail).

  SQLITE_THREADSAFE=2
      Any number of threads, as long as each uses a connection of its own: one that writes, and
      others that read if they are ever wanted. That is the rule src/store/db.h gives its callers.
      0 would forbid the second thread altogether; 1 would lock around every single call to allow
      two threads on one connection, which src/store does not allow anyway.

  SQLITE_OMIT_LOAD_EXTENSION
      No SQL can make the game load a DLL.

  SQLITE_TRUSTED_SCHEMA=0
      Whatever is written in the file's own table definitions cannot call functions with side
      effects. The file lies where any program of the user can change it.

  SQLITE_DQS=0
      "text" in double quotes is a name, never a text. Otherwise a misspelt column name in double
      quotes is quietly taken for a text, and the mistake never shows.

  SQLITE_TEMP_STORE=3
      Working space for sorting and the like is kept in memory. The plugin may write one database
      in one folder; it must not leave temporary files elsewhere.

  SQLITE_MAX_MMAP_SIZE=0
      The database is read and written with ordinary calls, not mapped into memory. The game is a
      32-bit program and needs its address space, and a failing disk then gives an error code
      instead of an access violation inside the game. (The small -shm file that the write-ahead
      log needs is mapped all the same; SQLite catches faults there itself in builds by MSVC, so
      SQLITE_OMIT_SEH must stay unset.)

  SQLITE_DEFAULT_MEMSTATUS=0
      No counting of memory in use; nobody asks for it.

  SQLITE_OMIT_DEPRECATED, SQLITE_OMIT_SHARED_CACHE, SQLITE_OMIT_PROGRESS_CALLBACK,
  SQLITE_OMIT_DECLTYPE
      Things the plugin has no use for. SQLite's makers advise against leaving parts out of this
      one-file form in general, because most of those switches need the parser made anew; these
      four are in the set they recommend and always test
      (https://www.sqlite.org/compile.html#recommended_compile_time_options).

From that same recommended set, not used:
  SQLITE_DEFAULT_WAL_SYNCHRONOUS=1   it lets the last commits be lost when the power goes, and
                                     src/store wants them kept (tests/test_store_crash.cpp shows
                                     the difference)
  SQLITE_OMIT_AUTOINIT               saves nothing that matters and crashes if a call is forgotten
  the others                         a little speed in cases that do not occur here

Settings that belong to an open file and not to the build (write-ahead log, synchronous = FULL,
references between tables enforced) are made in src/store/db.cpp, with the reasons.

Size: compiled for speed it is 799 KB of the test program. Compiled for size (/O1) it would be
557 KB. That was only measured, not taken: on the development machine Windows refused to start the
program that had been linked for the comparison, very likely the antivirus, and that was left there.
