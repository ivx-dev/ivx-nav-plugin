load("@rules_cc//cc:defs.bzl", "cc_library")

cc_library(
    name = "sqlite",
    srcs = ["sqlite3.c"],
    hdrs = ["sqlite3.h"],
    copts = ["-O2", "-fPIC", "-w"],
    includes = ["."],
    local_defines = ["SQLITE_ENABLE_FTS5", "SQLITE_OMIT_LOAD_EXTENSION", "SQLITE_DQS=0", "SQLITE_THREADSAFE=2", "SQLITE_DEFAULT_MEMSTATUS=0"],
    visibility = ["//visibility:public"],
)
