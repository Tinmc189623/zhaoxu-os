/* Library sonames for the Zhaoxu port.  The static build does not create
   shared objects with these names yet, but glibc's NSS/dlopen helpers
   reference the constants at compile time. */
#ifndef ZHAOXU_GNU_LIB_NAMES_H
#define ZHAOXU_GNU_LIB_NAMES_H 1

#define LD_SO                "ld-zxe.zxe"
#define LIBC_SO              "libc.so.6"
#define LIBPTHREAD_SO        "libpthread.so.0"
#define LIBDL_SO             "libdl.so.2"
#define LIBM_SO              "libm.so.6"
#define LIBRESOLV_SO         "libresolv.so.2"
#define LIBRT_SO             "librt.so.1"
#define LIBUTIL_SO           "libutil.so.1"
#define LIBANL_SO            "libanl.so.1"
#define LIBNSL_SO            "libnsl.so.1"
#define LIBCRYPT_SO          "libcrypt.so.1"
#define LIBBROKENLOCALE_SO   "libBrokenLocale.so.1"
#define LIBMVEC_SO           "libmvec.so.1"

/* NSS service modules looked up by nss_module.c. */
#define LIBNSS_FILES_SO      "libnss_files.so.2"
#define LIBNSS_DNS_SO        "libnss_dns.so.2"
#define LIBNSS_COMPAT_SO     "libnss_compat.so.2"
#define LIBNSS_DB_SO         "libnss_db.so.2"
#define LIBNSS_HESIOD_SO     "libnss_hesiod.so.2"
#define LIBNSS_LDAP_SO       "libnss_ldap.so.2"
#define LIBNSS_NIS_SO        "libnss_nis.so.2"
#define LIBNSS_NISPLUS_SO    "libnss_nisplus.so.2"

#endif
