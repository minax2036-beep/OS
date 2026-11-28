# Mina OS

x86_64 向けにゼロから開発する独立したオペレーティングシステム。

## 方針
- 64-bit x86_64 専用
- 独自カーネル（C / freestanding）
- UART・シリアルコンソールは実装しない
- 画面出力はフレームバッファを使用
- 起動には Limine bootloader を使用し、OS本体は独自実装する
- GitHub Actions で ISO を自動ビルド

Limine は起動時にカーネルをロードする役割だけを担当する。カーネルやOS機能はこのリポジトリで実装する。

## 現在の開発段階
**Stage 0 — x86_64 boot foundation**
- [x] x86_64 freestanding カーネルの土台
- [x] Limine framebuffer request
- [x] UART / serial 出力なし
- [x] 起動画面の初期描画
- [x] GitHub Actions による ISO ビルド
- [ ] QEMU での起動確認
- [ ] メモリ管理
- [ ] 割り込み・タイマー
- [ ] キーボード入力
- [ ] GUI 基盤
- [ ] ストレージ・ファイルシステム

## ビルド
GitHub Actions の **Build OS** workflow を実行すると、起動用 ISO が artifact として生成される。

ローカルビルドには Clang/LLVM、GNU Make、Limine binary、xorriso が必要。

```sh
git clone https://github.com/minax2036-beep/OS.git
cd OS
git clone --depth=1 --branch=v12.x-binary https://github.com/Limine-Bootloader/Limine.git limine
make iso
```

## ライセンス
OS 本体のライセンスは今後明記する。Limine は upstream のライセンスに従う。
