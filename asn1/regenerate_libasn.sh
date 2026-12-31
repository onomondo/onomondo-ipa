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

# Re-apply patches to generated sourcecode
cd "$ROOT"
for p in ./asn1/0*.patch; do
	patch -p1 --no-backup-if-mismatch < "$p"
done
# BSD/macOS patch backs up every patched file under --no-backup-if-mismatch.
rm -f src/ipa/libasn/*.orig
