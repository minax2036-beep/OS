# Mina OS

x86_64 向けにゼロから開発する独立したオペレーティングシステム。

## 方針
- 64-bit x86_64 専用
- 独自カーネル（C / freestanding）
- UART・シリアルコンソールは実装しない
- 画面出力は Limine framebuffer を使用
- 起動には Limine bootloader を使用し、OS本体はこのリポジトリで実装
- GitHub Actions で ISO を自動ビルド

## 現在の開発段階
**Stage 1 — graphical shell prototype**

- [x] x86_64 freestanding カーネル
- [x] Limine framebuffer の取得と検証
- [x] MinaOS ロック画面
- [x] PS/2 キーボードのポーリング入力
- [x] デスクトップとタスクバー
- [x] スタートメニュー
- [x] 設定画面のUIプロトタイプ
- [x] ファイルエクスプローラーのUIプロトタイプ
- [x] キー入力できる簡易メモ帳
- [x] GitHub Actions による ISO ビルド
- [ ] マウス入力
- [ ] 割り込み・タイマー・正確な時計
- [ ] メモリ管理
- [ ] ストレージ・ファイルシステム
- [ ] ウィンドウのドラッグ・リサイズ
- [ ] アプリの永続保存

## 操作方法（現段階）
- ロック画面：Enter でデスクトップへ
- デスクトップ：Enter でスタートメニューを開閉
- F1：設定
- F2：ファイルエクスプローラー（現状はUIプロトタイプ）
- F3：メモ帳
- メモ帳：文字入力、Backspace で削除
- Esc：アプリ／メニューを閉じる

キーボード入力は現時点でレガシーPS/2コントローラーをポーリングしている。USB HID、マウス、割り込み駆動入力は未実装。メモ帳の内容はRAM上のみで、再起動すると消える。

## ビルド
GitHub Actions の **Build OS** workflow を実行すると、起動用 ISO が artifact として生成される。

ローカルビルドには Clang/LLVM、GNU Make、Limine binary、xorriso が必要。
