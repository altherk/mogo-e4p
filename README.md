# mogo E4p 1.3.4 · LGPL 重新链接 / Relinking

[对应源码 / Source](https://github.com/chopper1026/mogo-e4p/tree/744d0f30c4a0dd2eb7fe9a8c0a9d8bfdc6b9c3e5) · [CI](https://github.com/chopper1026/mogo-e4p/actions/runs/49432365354) · IDF `fff9895c82d744c7237be8847347bdd1b07c6643`

先还原同次构建材料。/ Reconstruct the exact build inputs:

```sh
shasum -a 256 -c SHA256SUMS
cat chunks/part-* > official-relink.zip
shasum -a 256 -c RELINK_ARCHIVE.sha256
unzip official-relink.zip -d relink-inputs
(cd relink-inputs && shasum -a 256 -c ../INPUT_SHA256SUMS)
```

将 `relink-inputs/` 内容覆盖到已解压的上述源码根，在根目录执行：
Overlay `relink-inputs/` on the extracted source tree and run at its root:

```sh
docker run --rm --platform linux/amd64 -v "$PWD:/__w/mogo-e4p/mogo-e4p" -w /__w/mogo-e4p/mogo-e4p --entrypoint /bin/bash espressif/idf@sha256:81893c71bb5e570088901f21def8684c25cd2a9020281bd01b843a7655edb18c -ec '. "$IDF_PATH/export.sh"; cd build; cp Read_Pico.elf reference.elf; bash relink-command.sh; cmp reference.elf Read_Pico.elf'
```

可替换修改后重建的 LGPL 库并重新链接（此时不比较原 ELF）。项目条款不限制第三方许可授予的修改、调试和重链接权利。
Replace any rebuilt LGPL library and relink without comparing to the original ELF. Third-party rights to modify, debug and relink remain intact.
