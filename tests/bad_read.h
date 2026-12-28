// A file layer between SQLite and Windows in which one read fails: a disk that has trouble, or another program that has that part of
// the file for itself just then. What is in the file is as it was. In effect as long as there is one of these.
#pragma once

#include "sqlite3.h"

struct BadRead {
    static inline int left = -1;    // so many more reads go well, and the next one fails; -1: none does
    static inline int error = 23;   // what Windows says to that one; 23: ERROR_CRC
    static inline int failed = 0;

    BadRead()
    {
        windows_ = sqlite3_vfs_find(nullptr);
        layer_ = *windows_;
        layer_.zName = "tv_bad_read";
        layer_.xOpen = &Open;
        layer_.xGetLastError = &GetLast;
        left = -1;
        failed = 0;
        file_ = nullptr;
        sqlite3_vfs_register(&layer_, 1);
    }
    ~BadRead()
    {
        sqlite3_vfs_unregister(&layer_);
        sqlite3_vfs_register(windows_, 1);
    }
    BadRead(const BadRead&) = delete;
    BadRead& operator=(const BadRead&) = delete;

private:
    static int Read(sqlite3_file* file, void* bytes, int length, sqlite3_int64 at)
    {
        if (left == 0) {
            left = -1;
            ++failed;
            file_ = file;
            return SQLITE_IOERR_READ;
        }
        if (left > 0)
            --left;
        return plain_.xRead(file, bytes, length, at);
    }
    // As SQLite's own layer for Windows has it: the file remembers what Windows said when it last failed.
    static int Control(sqlite3_file* file, int what, void* value)
    {
        if (what == SQLITE_FCNTL_LAST_ERRNO && file == file_) {
            *static_cast<int*>(value) = error;
            return SQLITE_OK;
        }
        return plain_.xFileControl(file, what, value);
    }
    static int GetLast(sqlite3_vfs*, int length, char* text)
    {
        return file_ != nullptr ? error : windows_->xGetLastError(windows_, length, text);
    }
    static int Open(sqlite3_vfs*, sqlite3_filename name, sqlite3_file* file, int flags, int* result)
    {
        if (file == file_)
            file_ = nullptr;
        const int code = windows_->xOpen(windows_, name, file, flags, result);
        if (file->pMethods != nullptr) {
            plain_ = failing_ = *file->pMethods;
            failing_.xRead = &Read;
            failing_.xFileControl = &Control;
            file->pMethods = &failing_;
        }
        return code;
    }

    static inline sqlite3_vfs layer_;
    static inline sqlite3_vfs* windows_ = nullptr;
    static inline sqlite3_io_methods plain_, failing_;
    static inline sqlite3_file* file_ = nullptr;  // the one that failed last
};

// SQLite tries a part that another program has locked eleven times over more than a second. Not in the tests.
struct ShortWaits {
    ShortWaits() { Set(1, 1); }
    ~ShortWaits() { Set(10, 25); }
    static void Set(int times, int milliseconds)
    {
        sqlite3* any = nullptr;
        int waits[2] = {times, milliseconds};
        if (sqlite3_open(":memory:", &any) == SQLITE_OK) {
            sqlite3_exec(any, "CREATE TEMP TABLE t(x)", nullptr, nullptr, nullptr);
            sqlite3_file_control(any, "temp", SQLITE_FCNTL_WIN32_AV_RETRY, waits);
        }
        sqlite3_close(any);
    }
};
