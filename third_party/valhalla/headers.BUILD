load("@rules_cc//cc:defs.bzl", "cc_library")

# A library of headers alone, as Valhalla's submodules are.
cc_library(
    name = "headers",
    hdrs = glob(["include/**", "*.h"], allow_empty = True),
    includes = ["include", "."],
    visibility = ["//visibility:public"],
)
