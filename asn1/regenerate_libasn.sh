#!/bin/bash
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)

# Another asn1c version writes different code for every file.
EXPECTED_ASN1C_VERSION="0.9.29"
ACTUAL_ASN1C_VERSION=$(asn1c -version 2>&1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -1)
if [ "$ACTUAL_ASN1C_VERSION" != "$EXPECTED_ASN1C_VERSION" ]; then
	echo "ERROR: asn1c $EXPECTED_ASN1C_VERSION required, found ${ACTUAL_ASN1C_VERSION:-none}." >&2
	echo "Regenerating with a different asn1c rewrites all of libasn; aborting." >&2
	exit 1
fi

cd "$ROOT/src/ipa/libasn"

# Remove an old implementation
rm -f *.c
rm -f *.h

# Compile ASN.1 specification to actual C implementation
# The RSP interfaces carry DER only (SGP.22 5.7.2, SGP.32 6.1.1), and nothing
# calls asn_check_constraints(). The type tables point to the OER, PER and
# constraint code, so the linker cannot drop it.
asn1c -fcompound-names -no-gen-example -no-gen-OER -no-gen-PER -fno-constraints \
      ../../../asn1/PKIX1Explicit88.asn \
      ../../../asn1/PKIX1Implicit88.asn \
      ../../../asn1/PEDefinitions.asn \
      ../../../asn1/RSPDefinitions.asn \
      ../../../asn1/SGP32Definitions.asn

# Remove file(s) we do not need
rm ./Makefile.am.libasncodec

# Generate CMakeLists.txt
echo "#CAUTION: autgenerated file, do not change, see "`basename $0` > CMakeLists.txt
echo 'add_library(libasn STATIC' >> CMakeLists.txt
printf '%s\n' *.h *.c | LC_ALL=C sort >> CMakeLists.txt
echo ')' >> CMakeLists.txt
echo 'target_include_directories(libasn PUBLIC ${CMAKE_SOURCE_DIR}/include PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})' >> CMakeLists.txt
echo '# PUBLIC: without them the headers include OER files that are not generated.' >> CMakeLists.txt
echo 'target_compile_definitions(libasn PUBLIC ASN_DISABLE_OER_SUPPORT ASN_DISABLE_PER_SUPPORT)' >> CMakeLists.txt
echo '# Wire codecs (BER/DER) are all the library consumes; XER, compare, random-fill' >> CMakeLists.txt
echo '# and the constraint-failure message strings (never consumed - no ctfailcb) are' >> CMakeLists.txt
echo '# compiled out. print_struct is the SHOW_ASN_OUTPUT debug facility.' >> CMakeLists.txt
echo 'target_compile_definitions(libasn PUBLIC ASN_DISABLE_XER_SUPPORT ASN_DISABLE_COMPARE_SUPPORT ASN_DISABLE_RFILL_SUPPORT ASN_DISABLE_CONSTRAINT_MSG)' >> CMakeLists.txt
echo 'if (NOT SHOW_ASN_OUTPUT)' >> CMakeLists.txt
echo '  target_compile_definitions(libasn PUBLIC ASN_DISABLE_PRINT_SUPPORT)' >> CMakeLists.txt
echo 'endif()' >> CMakeLists.txt
echo 'target_compile_options(libasn PRIVATE -Wall)' >> CMakeLists.txt
echo 'if (M32)' >> CMakeLists.txt
echo '  set_target_properties(libasn PROPERTIES COMPILE_FLAGS "-m32" LINK_FLAGS "-m32")' >> CMakeLists.txt
echo 'endif()' >> CMakeLists.txt


# Re-apply patches to generated sourcecode
cd "$ROOT"
for p in ./asn1/0*.patch; do
	patch -p1 --no-backup-if-mismatch < "$p"
done
# BSD/macOS patch backs up every patched file under --no-backup-if-mismatch.
rm -f src/ipa/libasn/*.orig
