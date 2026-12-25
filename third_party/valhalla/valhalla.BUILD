load("@rules_cc//cc:defs.bzl", "cc_library")

# Valhalla for routes alone, as src/CMakeLists.txt with every option off: no HTTP client, no service, no builder of
# tiles. There is nothing in it that opens a network.

EMBED = "@@//third_party/valhalla:embed"
ZONES = ["africa", "antarctica", "asia", "australasia", "backward", "etcetera", "europe", "northamerica", "southamerica"]

[genrule(
    name = "zone_" + z,
    srcs = ["@valhalla_tz//:" + z],
    outs = ["generated/date_time_%s.h" % z],
    cmd = "$(execpath %s) $@ date_time_%s=$<" % (EMBED, z),
    tools = [EMBED],
) for z in ZONES]

genrule(
    name = "windows_zones",
    srcs = ["date_time/windowsZones.xml"],
    outs = ["generated/date_time_windows_zones.h"],
    cmd = "$(execpath %s) $@ date_time_windows_zones_xml=$<" % EMBED,
    tools = [EMBED],
)

genrule(
    name = "leapseconds",
    srcs = ["@valhalla_tz//:leapseconds.awk", "@valhalla_tz//:leap-seconds.list"],
    outs = ["generated/date_time_leapseconds.h"],
    cmd = "awk -v EXPIRES_LINE=0 -f $(location @valhalla_tz//:leapseconds.awk) $(location @valhalla_tz//:leap-seconds.list) > $(@D)/leapseconds" +
          " && $(execpath %s) $@ date_time_leapseconds=$(@D)/leapseconds" % EMBED,
    tools = [EMBED],
)

genrule(
    name = "locales",
    srcs = glob(["locales/*.json"]),
    outs = ["generated/locales.h"],
    cmd = "$(execpath %s) $@ $(SRCS)" % EMBED,
    tools = [EMBED],
)

PROTOS = [f.split("/")[-1][:-6] for f in glob(["proto/descriptors/*.proto"])]

# They import each other by their bare names, and are included as valhalla/proto/NAME.pb.h.
genrule(
    name = "protos",
    srcs = glob(["proto/descriptors/*.proto"]),
    outs = ["generated/valhalla/proto/%s.pb.%s" % (p, e) for p in PROTOS for e in ("h", "cc")],
    cmd = "$(execpath @noble_grpc//:protoc) --proto_path=$$(dirname $(execpath proto/descriptors/api.proto)) " +
          "--cpp_out=$(RULEDIR)/generated/valhalla/proto $(SRCS)",
    tools = ["@noble_grpc//:protoc"],
)

cc_library(
    name = "valhalla",
    srcs = glob(
        ["src/*/*.cc", "src/*/*.cpp", "src/*/*.h", "src/*.h"],
        exclude = ["src/mjolnir/**"],
    ) + ["src/" + f + ".cc" for f in ["config", "filesystem_utils", "worker", "proto_conversions", "exceptions"]] + [
        "generated/date_time_leapseconds.h",
        "generated/date_time_windows_zones.h",
        "generated/locales.h",
    ] + ["generated/date_time_%s.h" % z for z in ZONES] + ["generated/valhalla/proto/%s.pb.cc" % p for p in PROTOS],
    hdrs = glob(["valhalla/**/*.h"]) + ["generated/valhalla/proto/%s.pb.h" % p for p in PROTOS],
    copts = [
        "-std=c++20",
        "-O2",
        "-DNDEBUG",
        "-fPIC",
        "-w",
    ],
    defines = ["HAS_REMOTE_API=0", "AUTO_DOWNLOAD=0"],
    includes = [
        ".",
        "generated",
        "generated/valhalla",
        "generated/valhalla/proto",
        "src",
        "valhalla",
    ],
    visibility = ["//visibility:public"],
    deps = [
        "@boost.algorithm",
        "@boost.container",
        "@boost.format",
        "@boost.geometry",
        "@boost.heap",
        "@boost.intrusive",
        "@boost.lexical_cast",
        "@boost.optional",
        "@boost.property_tree",
        "@boost.serialization",
        "@boost.smart_ptr",
        "@boost.tokenizer",
        "@boost.variant",
        "@noble_grpc//:grpc++",  # for its protobuf alone
        "@valhalla_date//:headers",
        "@valhalla_flatbush//:headers",
        "@valhalla_protozero//:headers",
        "@valhalla_rapidjson//:headers",
        "@valhalla_statsd//:headers",
        "@valhalla_unordered_dense//:headers",
        "@valhalla_vtzero//:headers",
        "@zlib",
    ],
)
