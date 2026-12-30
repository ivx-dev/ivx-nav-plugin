SUMMARY = "Navigation: the map and turn by turn, offline. Process and view, without maps"
HOMEPAGE = "https://github.com/ivx-dev/ivx-nav-plugin"
LICENSE = "Apache-2.0 & MIT & BSD-2-Clause & BSL-1.0 & ISC & OFL-1.1"
LIC_FILES_CHKSUM = "file://LICENSE;md5=86d3f3a95c324c9479bd8986968f4327 file://THIRD_PARTY_LICENSES.md;md5=e957837ff0223d639ded43eee5ccfa9c"

# The repository is private: a build that has no access to it names a clone of its own.
IVX_NAVIGATION_GIT ??= "github.com/ivx-dev/ivx-nav-plugin.git"
IVX_NAVIGATION_PROTOCOL ??= "https"
# SRCREV_own and SRCREV_hmi are the image's. That of hmi is the image's own commit of ivx-hmi, its lock's: IVI Core refuses a view of
# another interface. The other nine are at MODULE.bazel's commits: no archives,
# which GitHub may pack anew.
SRC_URI = "git://${IVX_NAVIGATION_GIT};protocol=${IVX_NAVIGATION_PROTOCOL};branch=main;name=own;destsuffix=own \
           git://github.com/ivx-dev/ivx-hmi.git;protocol=https;branch=main;name=hmi;destsuffix=hmi \
           git://github.com/valhalla/valhalla.git;protocol=https;nobranch=1;name=valhalla;destsuffix=nav-sources/valhalla \
           git://github.com/HowardHinnant/date.git;protocol=https;nobranch=1;name=date;destsuffix=nav-sources/date \
           git://github.com/chusitoo/flatbush.git;protocol=https;nobranch=1;name=flatbush;destsuffix=nav-sources/flatbush \
           git://github.com/mapbox/protozero.git;protocol=https;nobranch=1;name=protozero;destsuffix=nav-sources/protozero \
           git://github.com/Tencent/rapidjson.git;protocol=https;nobranch=1;name=rapidjson;destsuffix=nav-sources/rapidjson \
           git://github.com/vthiery/cpp-statsd-client.git;protocol=https;nobranch=1;name=statsd;destsuffix=nav-sources/statsd \
           git://github.com/eggert/tz.git;protocol=https;nobranch=1;name=tz;destsuffix=nav-sources/tz \
           git://github.com/martinus/unordered_dense.git;protocol=https;nobranch=1;name=unordered_dense;destsuffix=nav-sources/unordered_dense \
           git://github.com/mapbox/vtzero.git;protocol=https;nobranch=1;name=vtzero;destsuffix=nav-sources/vtzero \
           file://ivx-navigation.scope file://data-maps.mount file://90-ivx-maps.rules \
           file://ivx-navigation-maps.conf file://ivx-navigation-maps.socket file://ivx-navigation-maps@.service"
SRCREV_valhalla = "5c7f918e61306521d79cc4496d40c19c5305fa4b"
SRCREV_date = "b2e917ce6ca8dc11403772f6161b8f69f808c38b"
SRCREV_flatbush = "b7a28a07bb97f708c9a8780b3d7af3908429baa8"
SRCREV_protozero = "f379578a3f7c8162aac0ac31c2696de09a5b5f93"
SRCREV_rapidjson = "083f359f5c36198accc2b9360ce1e32a333231d9"
SRCREV_statsd = "b60bc7bb930df664b4ab9573ad8bee80d29dc72d"
SRCREV_tz = "a6cb1a1cebcc96269a02b25323c1a9424e3349a8"
SRCREV_unordered_dense = "73f3cbb237e84d483afafc743f1f14ec53e12314"
SRCREV_vtzero = "d4e8e099a32c37dfb54c04539ce73851bbe35917"
# Both are in the version: the package is built with ivx-hmi's sources and asks for just that base, and two contents never have one version.
SRCREV_FORMAT = "own_hmi"
PV = "0.1+git"
S = "${UNPACKDIR}/own"

inherit qt6-cmake pkgconfig python3native systemd ivx-plugin

DEPENDS = "qtbase qtbase-native qtdeclarative qtdeclarative-native qtsvg maplibre-native-qt theia-node artheia-native \
           nanopb-generator-native protobuf-native nanopb-runtime grpc grpc-native protobuf boost sqlite3 zlib curl"

IVX_NAVIGATION_VEHICLE ??= "IVX_VEHICLE_BROKER=127.0.0.1:55555;IVX_VEHICLE_BROKER_CA=/etc/kuksa-val/CA.pem;IVX_VEHICLE_BROKER_NAME=localhost;\
IVX_VEHICLE_BROKER_TOKEN=/etc/ivx/vehicle/ivx-navigation.token"
EXTRA_OECMAKE += "-DIVX_HMI=${UNPACKDIR}/hmi -DNAV_SOURCES=${UNPACKDIR}/nav-sources '-DIVX_NAVIGATION_VEHICLE=${IVX_NAVIGATION_VEHICLE}'"

do_install:append() {
    install -D -m 0644 ${UNPACKDIR}/ivx-navigation.scope ${D}${sysconfdir}/ivx/vehicle/ivx-navigation.scope
    install -D -m 0644 ${UNPACKDIR}/data-maps.mount ${D}${systemd_system_unitdir}/data-maps.mount
    install -m 0644 ${UNPACKDIR}/ivx-navigation-maps.socket ${UNPACKDIR}/ivx-navigation-maps@.service ${D}${systemd_system_unitdir}/
    install -D -m 0644 ${UNPACKDIR}/90-ivx-maps.rules ${D}${nonarch_base_libdir}/udev/rules.d/90-ivx-maps.rules
    install -D -m 0644 ${UNPACKDIR}/ivx-navigation-maps.conf ${D}${nonarch_libdir}/tmpfiles.d/ivx-navigation-maps.conf
    install -D -m 0644 ${S}/THIRD_PARTY_LICENSES.md ${D}${datadir}/ivx/plugins/navigation/THIRD_PARTY_LICENSES.md
}

# The plugin's package comes from the marketplace too, so it has files in the plugin's own places alone. What it may read of the vehicle,
# and the maps' disk and folder, are ivx-navigation-system: a bundle brings it, never the marketplace, and a car without it refuses the plugin.
PACKAGES = "${PN}-dbg ivx-navigation-system ${PN}"
SUMMARY:ivx-navigation-system = "What the bundle brings for the navigation: what it may read of the vehicle, the maps' disk, the folder of those that a person loads, and the way to the ground station's"
FILES:ivx-navigation-system = "${sysconfdir}/ivx/vehicle/ivx-navigation.scope ${systemd_system_unitdir}/data-maps.mount \
                               ${nonarch_base_libdir}/udev/rules.d/90-ivx-maps.rules \
                               ${nonarch_libdir}/tmpfiles.d/ivx-navigation-maps.conf \
                               ${systemd_system_unitdir}/ivx-navigation-maps.socket ${systemd_system_unitdir}/ivx-navigation-maps@.service"
SYSTEMD_PACKAGES = "ivx-navigation-system"
SYSTEMD_SERVICE:ivx-navigation-system = "ivx-navigation-maps.socket"
# Whose a list of maps is, it asks the tool that the marketplace asks too
RDEPENDS:ivx-navigation-system = "mender-artifact"
FILES:${PN} = "${datadir}/ivx/plugins/navigation ${libexecdir}/ivx/navigation ${nonarch_libdir}/theia/tree.d/ivx-navigation.json \
               ${nonarch_libdir}/tmpfiles.d/ivx-plugin-navigation.conf"
RDEPENDS:${PN} = "ivx-system-ui ivx-navigation-system"
# The view is in the plugin's folder, not below libdir (ivx-hmi ivi-core/README.md), and finds its library of items beside itself.
INSANE_SKIP:${PN} += "libdir"
INSANE_SKIP:${PN}-dbg += "libdir"
PRIVATE_LIBS:${PN} = "libNavigationItems.so"
# The other source trees are outside of S, and their folders must not be in what is built.
DEBUG_PREFIX_MAP:append = " -ffile-prefix-map=${UNPACKDIR}=${TARGET_DBGSRC_DIR}"
