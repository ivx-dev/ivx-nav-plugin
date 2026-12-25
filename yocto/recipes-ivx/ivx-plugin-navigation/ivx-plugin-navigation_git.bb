SUMMARY = "Navigation: the map and turn by turn, offline. Process and view, without maps"
HOMEPAGE = "https://github.com/ivx-dev/ivx-nav-plugin"
LICENSE = "Apache-2.0 & MIT & BSD-2-Clause & BSL-1.0 & ISC & OFL-1.1"
LIC_FILES_CHKSUM = "file://LICENSE;md5=86d3f3a95c324c9479bd8986968f4327 file://THIRD_PARTY_LICENSES.md;md5=ccec14ec9d6fab04c33ebe8c67e35fcc"

# The repository is private: a build that has no access to it names a clone of its own.
IVX_NAVIGATION_GIT ??= "github.com/ivx-dev/ivx-nav-plugin.git"
IVX_NAVIGATION_PROTOCOL ??= "https"
# SRCREV_own and SRCREV_hmi are the image's. That of hmi is the image's own commit of ivx-hmi, its lock's: IVI Core refuses a view of
# another interface. The archives are those of MODULE.bazel.
SRC_URI = "git://${IVX_NAVIGATION_GIT};protocol=${IVX_NAVIGATION_PROTOCOL};branch=main;name=own;destsuffix=own \
           git://github.com/ivx-dev/ivx-hmi.git;protocol=https;branch=main;name=hmi;destsuffix=hmi \
           https://github.com/valhalla/valhalla/archive/5c7f918e61306521d79cc4496d40c19c5305fa4b.tar.gz;name=valhalla;downloadfilename=ivx-nav-valhalla-5c7f918e61306521d79cc4496d40c19c5305fa4b.tar.gz;subdir=nav-sources/valhalla;striplevel=1 \
           https://github.com/HowardHinnant/date/archive/b2e917ce6ca8dc11403772f6161b8f69f808c38b.tar.gz;name=date;downloadfilename=ivx-nav-date-b2e917ce6ca8dc11403772f6161b8f69f808c38b.tar.gz;subdir=nav-sources/date;striplevel=1 \
           https://github.com/chusitoo/flatbush/archive/b7a28a07bb97f708c9a8780b3d7af3908429baa8.tar.gz;name=flatbush;downloadfilename=ivx-nav-flatbush-b7a28a07bb97f708c9a8780b3d7af3908429baa8.tar.gz;subdir=nav-sources/flatbush;striplevel=1 \
           https://github.com/mapbox/protozero/archive/f379578a3f7c8162aac0ac31c2696de09a5b5f93.tar.gz;name=protozero;downloadfilename=ivx-nav-protozero-f379578a3f7c8162aac0ac31c2696de09a5b5f93.tar.gz;subdir=nav-sources/protozero;striplevel=1 \
           https://github.com/miloyip/rapidjson/archive/083f359f5c36198accc2b9360ce1e32a333231d9.tar.gz;name=rapidjson;downloadfilename=ivx-nav-rapidjson-083f359f5c36198accc2b9360ce1e32a333231d9.tar.gz;subdir=nav-sources/rapidjson;striplevel=1 \
           https://github.com/vthiery/cpp-statsd-client/archive/b60bc7bb930df664b4ab9573ad8bee80d29dc72d.tar.gz;name=statsd;downloadfilename=ivx-nav-statsd-b60bc7bb930df664b4ab9573ad8bee80d29dc72d.tar.gz;subdir=nav-sources/statsd;striplevel=1 \
           https://github.com/eggert/tz/archive/a6cb1a1cebcc96269a02b25323c1a9424e3349a8.tar.gz;name=tz;downloadfilename=ivx-nav-tz-a6cb1a1cebcc96269a02b25323c1a9424e3349a8.tar.gz;subdir=nav-sources/tz;striplevel=1 \
           https://github.com/martinus/unordered_dense/archive/73f3cbb237e84d483afafc743f1f14ec53e12314.tar.gz;name=unordered_dense;downloadfilename=ivx-nav-unordered_dense-73f3cbb237e84d483afafc743f1f14ec53e12314.tar.gz;subdir=nav-sources/unordered_dense;striplevel=1 \
           https://github.com/mapbox/vtzero/archive/d4e8e099a32c37dfb54c04539ce73851bbe35917.tar.gz;name=vtzero;downloadfilename=ivx-nav-vtzero-d4e8e099a32c37dfb54c04539ce73851bbe35917.tar.gz;subdir=nav-sources/vtzero;striplevel=1 \
           file://ivx-navigation.scope file://data-maps.mount"
SRC_URI[valhalla.sha256sum] = "2cc4e08e89eacd35e3ff694398c3d46ecdf9e2b29d218aff58df34d3ab859873"
SRC_URI[date.sha256sum] = "a1ace86bd5aa9db008ebb1c7bcecce152269ef241dc2432364b30056678ba92d"
SRC_URI[flatbush.sha256sum] = "29905d58b979e32d1a85debb8b0b7e50db591a14c01fc74bf10f9a2579f80183"
SRC_URI[protozero.sha256sum] = "841abeb25043b0e3c9e035f0816961406c7f76e3ab47228330133011c9d17aee"
SRC_URI[rapidjson.sha256sum] = "8862445fde95d39a5c194cf60bcac661f93713dba8f3f66af62c73c472d71b19"
SRC_URI[statsd.sha256sum] = "6322e37816256bd5bf02d8c11e6abeccee1cbc6f98b374ea4da22e75f0bb660b"
SRC_URI[tz.sha256sum] = "2fa687a968f2a68f92d22ac2e5226f70bd177738e1a27dd88cc7b1f29ab51511"
SRC_URI[unordered_dense.sha256sum] = "16188ed4804a670f6b00637a53e135190668dddc12b10f5233e20b403b9df9e2"
SRC_URI[vtzero.sha256sum] = "ee3a8f57d5ac0086f76818a8f53636773ef873944306e0e48af8ff2f88d2d31d"
SRCREV_FORMAT = "own"
PV = "0.1+git"
S = "${UNPACKDIR}/own"

inherit qt6-cmake pkgconfig python3native systemd

DEPENDS = "qtbase qtbase-native qtdeclarative qtdeclarative-native qtsvg maplibre-native-qt theia-node artheia-native \
           nanopb-generator-native protobuf-native nanopb-runtime grpc grpc-native protobuf boost sqlite3 zlib"

IVX_NAVIGATION_VEHICLE ??= "IVX_VEHICLE_BROKER=127.0.0.1:55555;IVX_VEHICLE_BROKER_CA=/etc/kuksa-val/CA.pem;IVX_VEHICLE_BROKER_NAME=localhost;\
IVX_VEHICLE_BROKER_TOKEN=/etc/ivx/vehicle/ivx-navigation.token"
EXTRA_OECMAKE += "-DIVX_HMI=${UNPACKDIR}/hmi -DNAV_SOURCES=${UNPACKDIR}/nav-sources '-DIVX_NAVIGATION_VEHICLE=${IVX_NAVIGATION_VEHICLE}'"

do_install:append() {
    install -D -m 0644 ${UNPACKDIR}/ivx-navigation.scope ${D}${sysconfdir}/ivx/vehicle/ivx-navigation.scope
    install -D -m 0644 ${UNPACKDIR}/data-maps.mount ${D}${systemd_system_unitdir}/data-maps.mount
    install -D -m 0644 ${S}/THIRD_PARTY_LICENSES.md ${D}${datadir}/ivx/plugins/navigation/THIRD_PARTY_LICENSES.md
}
SYSTEMD_SERVICE:${PN} = "data-maps.mount"

PACKAGES = "${PN}-dbg ${PN}"
FILES:${PN} = "${datadir}/ivx/plugins/navigation ${libexecdir}/ivx/navigation ${nonarch_libdir}/theia/tree.d/ivx-navigation.json \
               ${sysconfdir}/ivx/vehicle/ivx-navigation.scope ${systemd_system_unitdir}/data-maps.mount"
RDEPENDS:${PN} = "ivx-system-ui"
# The view is in the plugin's folder, not below libdir (ivx-hmi ivi-core/README.md), and finds its library of items beside itself.
INSANE_SKIP:${PN} += "libdir"
INSANE_SKIP:${PN}-dbg += "libdir"
PRIVATE_LIBS:${PN} = "libNavigationItems.so"
# The other source trees are outside of S, and their folders must not be in what is built.
DEBUG_PREFIX_MAP:append = " -ffile-prefix-map=${UNPACKDIR}=${TARGET_DBGSRC_DIR}"
