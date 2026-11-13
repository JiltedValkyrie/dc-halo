# #315 sharding 2: bitmaps.pak / bitmaps.json, single loop vs --chunks auto with the RAM guard (2026-11-12, scratch --out, MEASURED)

Old loop = b7's convert_bitmaps, 4 maps at once; chunked = bitmaps_chunks_315b, one map at a time, `--chunks auto` (bake_ram: free RAM, slots shared by every map).

| map | pak sha256[:16] | json sha256[:16] | old loop s | chunked s | chunked peak RAM MB | same |
|---|---|---|---|---|---|---|
| a30 | 58363aa42003c22e | 5ba3f7d7ed272185 | 57.4 | 13.7 | 2358 | yes |
| a50 | f670cbfc053857ad | 261306707a321a43 | 70.5 | 17.0 | 4998 | yes |
| a10 | 209ef769b729991c | db93d6600577aa8b | 76.1 | 19.6 | 5562 | yes |
| b30 | 89dbffdc2f4096c5 | 03d2e0a2c00c5bc3 | 77.1 | 21.4 | 3896 | yes |
| b40 | cc0cbddb091e2f61 | b2afe7b29a19da7a | 75.7 | 20.6 | 4980 | yes |
| c10 | 21b0c27ec0324885 | 2c8cf89e84c9be89 | 80.9 | 26.2 | 6182 | yes |
| c20 | c5ff646a37beebe0 | d9eb8a34672645e7 | 81.2 | 23.1 | 1756 | yes |
| c40 | addd56ee2a740afa | 05e0034e97245da3 | 83.7 | 19.7 | 5520 | yes |
| beavercreek | c228496b655d654b | 35c3a30860b06bdc | 25.0 | 5.5 | 761 | yes |
| bloodgulch | 615220a5ef14fa57 | fb5c7206500f479c | 28.0 | 6.0 | 795 | yes |
| d20 | 9ebe789641aefd47 | de536b3da51cc38d | 70.6 | 17.2 | 2306 | yes |
| boardingaction | 5fca3d8f4a5ab6ba | 56676a8be0060ab0 | 23.6 | 5.2 | 776 | yes |
| carousel | 16d2e0937b2b75bf | 10e44f810bf8af60 | 22.4 | 4.8 | 751 | yes |
| chillout | b6adec50defa2207 | d4390fdf2ef2ac6f | 21.3 | 4.5 | 763 | yes |
| damnation | a16cac673280f501 | e93e51761141072b | 24.8 | 5.2 | 792 | yes |
| hangemhigh | af2bd25a649c2345 | a554ed1bd499e178 | 22.5 | 5.1 | 773 | yes |
| d40 | fdd31524d10066fd | f866d2afc309d687 | 94.0 | 19.8 | 5116 | yes |
| longest | 1e1f6d2df5131771 | cc88cfc81fedc556 | 22.1 | 4.9 | 757 | yes |
| putput | 131d7e5d6a40d862 | fdafcc6bd5d8b4c3 | 19.5 | 4.3 | 738 | yes |
| prisoner | e10f55ae2acb422f | 4d23cec54dc7bce8 | 23.0 | 5.4 | 771 | yes |
| ratrace | 2ad7219ea991f692 | 04a15c4541c8b39d | 21.6 | 5.1 | 787 | yes |
| sidewinder | 5a0bb6f056ca8d7c | af4b7669ef7f58b9 | 25.2 | 5.8 | 836 | yes |
| wizard | b8bed16efcbc88a3 | ea3ce818a3b773ff | 20.9 | 4.9 | 735 | yes |

23 maps, 0 differ.
