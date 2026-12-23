# Changelog

## [0.1.0](https://github.com/onomondo/onomondo-ipa/compare/v0.0.2...v0.1.0) (2026-12-09)


### Features

* add an ipa_port_* memory port behind a system-heap switch ([#27](https://github.com/onomondo/onomondo-ipa/issues/27)) ([d53e4dc](https://github.com/onomondo/onomondo-ipa/commit/d53e4dc43a6b6f91ac098582e4ac5c43be299db1))


### Bug Fixes

* bound the nvstate deserializer ([#56](https://github.com/onomondo/onomondo-ipa/issues/56)) ([b63c11e](https://github.com/onomondo/onomondo-ipa/commit/b63c11e25d719ede3f1bf9593423370d302291cb))
* build the library cleanly with gcc -Wextra ([#60](https://github.com/onomondo/onomondo-ipa/issues/60)) ([77c666f](https://github.com/onomondo/onomondo-ipa/commit/77c666f30df57c53e41d2cc5eee228842c3905f2))
* do not free an uninitialised pointer when updateEim fails ([#57](https://github.com/onomondo/onomondo-ipa/issues/57)) ([cc5e100](https://github.com/onomondo/onomondo-ipa/commit/cc5e1000bbb7c4b7512068f3a84ca22da8b1aa16))
* harden parse_btlv_hdr ([#59](https://github.com/onomondo/onomondo-ipa/issues/59)) ([85ce778](https://github.com/onomondo/onomondo-ipa/commit/85ce778ff6d99f78bd00ae4b0a53882db7ecfd76))
* report ProfileInfoListError from an SGP.22 eUICC ([#55](https://github.com/onomondo/onomondo-ipa/issues/55)) ([c248f24](https://github.com/onomondo/onomondo-ipa/commit/c248f24109fe577e3a044ff03b1e013b5c1495cc))
* return an error when eUICC package execution fails ([#58](https://github.com/onomondo/onomondo-ipa/issues/58)) ([e29e084](https://github.com/onomondo/onomondo-ipa/commit/e29e08468e14b52d2c58f73c4eed192e8457e416))

## [0.0.2](https://github.com/onomondo/onomondo-ipa/compare/v0.0.1...v0.0.2) (2026-11-25)


### Bug Fixes

* adopt the upstream BER CHOICE infinite-loop fix (asn1c 0.9.29) ([#25](https://github.com/onomondo/onomondo-ipa/issues/25)) ([c68a327](https://github.com/onomondo/onomondo-ipa/commit/c68a327c83011d7f3305ae0ead827cf535cf00a9))
* switch on the GetBoundProfilePackage CHOICE, not InitiateAuthentication ([#26](https://github.com/onomondo/onomondo-ipa/issues/26)) ([6aaeb38](https://github.com/onomondo/onomondo-ipa/commit/6aaeb38a569e648c8305aa5bd4d300cc1ea6822a))
