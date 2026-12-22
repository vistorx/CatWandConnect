# netbird_lite in the firmware

The NetBird client behind Remote access ([ADR 0015](../../../docs/adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)).

- **Source:** <https://github.com/insight-it-gmbh/netbird-esp32>, directory `components/netbird_lite` at commit `3d416effdd8978b7388ccfba22440bfe13cbcec5`: release `v0.3.0` (`028f303`) with the component's `LICENSE`, `NOTICE`, `README.md` and `THIRD_PARTY_NOTICES.md` added after the tag. The sources are the same as in `v0.3.0` and in the ESP Component Registry's `insight-it-gmbh/netbird_lite` 0.3.0.
- **Licence:** Apache-2.0 (`upstream/LICENSE`). Keep `upstream/NOTICE` with every copy (section 4 of the licence). Vendored third-party code and its licences: `upstream/THIRD_PARTY_NOTICES.md`.
- **`upstream/`** holds those files unchanged (checksums below). It is built as a PlatformIO library against Arduino-ESP32's precompiled ESP-IDF, not with ESP-IDF's CMake: `library.json` lists the sources (`nbl_h2_lite.c`, not the nghttp2 backend `nbl_h2.c`).
- **`config/netbird_lite_kconfig.h`** replaces its Kconfig (8 peers, SNTP while the clock is unset).
- **Chips:** only linked where the chip can have PSRAM (`SOC_SPIRAM_SUPPORTED`, see `src/remote_access/netbird.cpp`): not on the ESP32-C3.
- **`config/netbird_lite_names.h`** renames netbird_lite's copy of wireguard-lwip and its crypto, which share their function names with microlink's copy.
- **`extra/`** is ours: the plain WireGuard tunnel of the WireGuard provider, on the same copy of wireguard-lwip. `extra/wg_tunnel.c` includes `wireguardif.c`, which is therefore not built on its own, to stop its timer. `library.json` raises `WIREGUARD_MAX_SRC_IPS` to 8 (upstream: 2) for its `AllowedIPs`. After an update, check that `wireguardif_tmr`, `peer_add_ip` and the `wireguard_device` fields it uses are still there.

Both headers are force-included in every netbird_lite source. PlatformIO doesn't track force-included headers: after changing one, delete `.pio/build/<env>/lib*/netbird_lite` before building.

To update: replace `upstream/` with the new release's `components/netbird_lite`, update this file and `library.json`, build every chip and add any name the link reports as a multiple definition to `netbird_lite_names.h`.

## Checksums (SHA-256)

```
d9d978db818a93667c48e0d4b71f2b6adb4811ddaf151c1c58157fb47341353a  CMakeLists.txt
77d417d049ec28ba4cb6bb19b6143da527d4c982c4b8f549d1d84e73d92c5399  Kconfig
cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30  LICENSE
dadbcc0de2fcd0c02c242d0fe9d989d3b98a4df97dc370173c1f0af653faf1a1  NOTICE
216579aee866f63102de2e80fdb73a5b2fb6a05204abd3101310f37d24896142  README.md
6bf1cfe4cd8e110c4149f17225d414690d1bb379363a9ce2745763cf81117269  THIRD_PARTY_NOTICES.md
46dd1f2122149a9049b5ad66a5da7b5ff26fb4e66651ae5b43f839045f7b09bd  idf_component.yml
b87c19e61a7fe3ab2fb436842aca2e7dae41d4f0d71b0aba5164a2c8416a8de5  include/netbird_lite.h
09546e27dc66a073772dfda723cacf656d171b114311681e6c69615e1bb76ba0  proto/nbl_mgmt.options
fc9cea7da98983c06ed29f9ec7339ae928ed972718013f91890e71995719ae5b  proto/nbl_mgmt.proto
7a1808c9faa3c25ca1ad2a383ba6c2a6fa13f0fa6113c1e6fc75f640afe70643  proto/nbl_signal.options
4b54d97a1b76a1bade1585af6321857cb4c0aebdacc5712683aa2af7f18278c8  proto/nbl_signal.proto
1ebdce7b78fedb0ed2914bfa041203e1ae2d95c183a7875c89dfe8b0e278839f  proto_gen/nbl_mgmt.pb.c
d27fe1b79e19d82986b677d6813186d79838c6a1ddd95985dd3b48f5ef2c6c64  proto_gen/nbl_mgmt.pb.h
9b90a328e060ebbc72c938dee187514e51f7d5a94a2ec7474c474759d8edd5ec  proto_gen/nbl_signal.pb.c
b3454aeb656a6834edb83b8dea2f471a109f7ad5ac33e1e6728de755e3f4cebb  proto_gen/nbl_signal.pb.h
be7d8db26d7c01e767e0739942ebd8c0de0e492bf16efdef82fd8a965592529a  src/nbl_acl.c
812700655bdce6f107cc63db6d61d95c8ffefb3ec8dc44f592fccd4cf3e383b3  src/nbl_acl.h
b5a238ea43989a05eed49462d6b0d0bdfc66483edc569aa138eab84394ea7a99  src/nbl_crypto.c
ee2ca499b9304107c4da448d4ee1875a7be0032ced623c56fd9ccbce4fddd1e8  src/nbl_crypto.h
8b7a14fce5468cd420ed1b39ad3c9dac3ba37c91a8eed3014bdc7595ece9a4fb  src/nbl_ctrl.c
5d87b68f0e2ff6775f765ea9b9e15349cc3c6b68a3133b895145b5ba92fe5594  src/nbl_grpc.c
e67b81f3bc595aad92d121f0353cb6fc96b95006462539427a4beafc74fe37fe  src/nbl_grpc.h
2fc2c54558985a2f76404ee2cd1570e001097f5cb4e94982c6c0cad8eaba5b77  src/nbl_h2.c
56c022113420bdd5c0e652016a51baa7c3579c9e767f5844b3eef314139d7fa3  src/nbl_h2.h
13a2777cf8281a89f31a2853a0ca053002128224eb3d02619a7ce492510b5c53  src/nbl_h2_lite.c
831b88710d585d51e78fae41146bb3637ef7791c9af7b9ab4f6384aad34f26f5  src/nbl_h2p.c
c1af7bacebf7a1364ebd9f0efec4a9ffd07b96f18237714d59701d075c306c6b  src/nbl_h2p.h
f951fb08a788105b9ed793782b0182c0347f89051048042ce620490df2f6e241  src/nbl_huff.inc
78ecd95b8cf9c205df606c9805a5eb8ef9c421e3327668b3ceeaf74747bdadae  src/nbl_netmap.c
a4762fb3254d4929cd02b6b406ae4ea605535c65a769332f59a2225917ccbb95  src/nbl_netmap.h
5358e0fd5d15af155e9ac7361445b1bbec98791d7f906b2b1c685917b0c39e6e  src/nbl_relay.c
219a9cd982c6d936af2582f40fe7cfa3260460dc12fbc34d9392de245e90b9a2  src/nbl_relay.h
ad2215f845955b0faa27be238bf4d303a2ffced4afc92671f03a098f4b50190a  src/nbl_relaymsg.c
7c040ee54ae6eb5cd717140a8318ae3e1fc4bc07f8f0a0c7663eef40abbc1257  src/nbl_relaymsg.h
6d62c65bd06aa969549af6518e0c4035c5e84bbf10a75ffbc046654a98df423d  src/nbl_wg.c
3ed929f4cb69fce2bf06be9a8c071536a249493b165944422c1efd73b2644ea8  src/nbl_wg.h
b5496f7eede82022bdfb4891fa9d67cabf9ad9a2aff953f9008ab065aa4d4c66  src/nbl_wire.h
e88d500e0fde7fb23d0b8c967723d43772f8ae590dfabbc5f69b1d1a23ce8e68  src/nbl_ws.c
ab25fcb4bb85ff1f18e53fb002754173f63d4b27126b1172157444a6bdda86d1  src/nbl_ws.h
e2f2fc8fe3faa7dcb09dbe995db48c6ec5c1f72705db915101e4a83fed44f66d  vendor/nanopb/LICENSE.txt
a2ecdca9fdaeef5f4972ed983540c0d6fb0a5c402a2e0b0349d7e1bc5e188d29  vendor/nanopb/pb.h
8d2ec28baaaf2b7a5e90e4cb2fa9700d21cef7f826f051a637c30b7a1e6a0516  vendor/nanopb/pb_common.c
6495a691aca68d6973f2274b5dd54b74fbb57f6b019c45fff255a857fe1abcfd  vendor/nanopb/pb_common.h
6c2fc2f357bffdb774c1d329b533e981498d58405c0b1ef066f5a87fd46b5a17  vendor/nanopb/pb_decode.c
1747746e5961de5789bcf0795588da0790cd18b2e4e706ad9c7099a0fa1cc83f  vendor/nanopb/pb_decode.h
d8dff2a1acc58683095a41b0dc3103ba46248e4a8d8c4e20f5810be04127b650  vendor/nanopb/pb_encode.c
9aa00fee4ff08adf0da16e33a55be08810ea657800a648dc78f82e89c60c10cf  vendor/nanopb/pb_encode.h
1999ab66ee3df2fdee0eb4ab19b045162b12635a8fc7039a7b4bfe44b33b3700  vendor/tweetnacl/README.txt
02e65bc3013ff2168983365e55906bc783c4c7e0a60d8100f17bb303a17175c4  vendor/tweetnacl/tweetnacl.c
43f29ad721d9927b747b0100ab4160c119e7bb180c7c98a66e4bf79d31244287  vendor/tweetnacl/tweetnacl.h
16d3e2f83875b478d228b17cf674662bd03f100fb7bacb2a9700cb579858c339  vendor/wireguard-lwip/LICENSE
3d6188517f684cd2f2a3c6526b9d04f34bccd2ea3b0eb3154db991eec7be5b34  vendor/wireguard-lwip/NBL-PATCH.diff
dea5f98cea68fc21532add79765715cfb2cd9e86481471f4d49a80b85f5fef78  vendor/wireguard-lwip/crypto.c
77180a1c30a5ce47bfeb8f21098bde9b6e7ddf74d8a7f4e3e8d08abe622eef73  vendor/wireguard-lwip/crypto.h
58b725ab01c57f638f2b5bdb7ae02446457c939c45c5f8b8aaa840e25d86bc34  vendor/wireguard-lwip/crypto/refc/blake2s.c
28095658b2429c68ec550b2b89674b519ac55f82a9d9f1e2ab6265eaf1cb674c  vendor/wireguard-lwip/crypto/refc/blake2s.h
274a36fceb31a6ebdfd295bfcaa691e9d33fa65ef9392aa8abb04ab9bc854615  vendor/wireguard-lwip/crypto/refc/chacha20.c
83209dce014806ae14b76c00f1649255c48b5529ab14f8dec2d9cc36adc48872  vendor/wireguard-lwip/crypto/refc/chacha20.h
f5a472f621f6a534cf278b7ae77ea4f6ab8e619f4c38ed26711868387a450881  vendor/wireguard-lwip/crypto/refc/chacha20poly1305.c
73ca5b8bdd9b502d93e25f3559724925a3569cafb541af41319a3adbadc6d626  vendor/wireguard-lwip/crypto/refc/chacha20poly1305.h
34033cb6df27078377900c3b5ed345dfaf225bffdd6a79173bf355aef139febe  vendor/wireguard-lwip/crypto/refc/poly1305-donna-32.h
c101ef36567ec83a6cc5bbff8dacfc5b6a6aa034bfe69509c986706dd5940520  vendor/wireguard-lwip/crypto/refc/poly1305-donna.c
48b59a6d1ce4f8ba522103396d69622ef056bcf680908b9c912273f1dac05db7  vendor/wireguard-lwip/crypto/refc/poly1305-donna.h
b1d6ece4743d0b02df2710a9c87d7120d0cac43112168c2197926c0b5a04034c  vendor/wireguard-lwip/crypto/refc/x25519-license.txt
8fe426cfcad07432031d27c0b4dc5c6696f5e45c4f110b813be0435d23f17ffa  vendor/wireguard-lwip/crypto/refc/x25519.c
dd05d099db5140e62cbf6f8189418541cb52de78618b4375abf28b55db99443f  vendor/wireguard-lwip/crypto/refc/x25519.h
0f68b9d60991102cae9991e1005902fe05d955e5cd8e608cfbd66fb8f8d33aa3  vendor/wireguard-lwip/wireguard-platform.h
258e8c6f287e6e74d34e59e4dd206816b8b99ec973174151c37878f1ff54b131  vendor/wireguard-lwip/wireguard.c
57645ce3e289a809bff8fb1ce869ab3bc1c4920873784b36b492e9942b66d123  vendor/wireguard-lwip/wireguard.h
fe3477f8ac925d1e35654ff4cec5adc57a47175ad4b367fefdbf234f7ca71860  vendor/wireguard-lwip/wireguardif.c
1dc6eee56b51ada781f5d689467a5908d99b55f576ddf66447d25d6a7cf3ae5e  vendor/wireguard-lwip/wireguardif.h
```
