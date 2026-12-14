# MADOROMI (試作 0.1)
弾いた鐘の音が眠って合唱になり、あとで少し間違えて思い出す楽器。

- 会社名 BedroomLab / メーカーコード Blab / プラグインコード Mdrm
- サンプルは使わず、すべて計算で音を作る
- 画面の下線の言葉を上下にドラッグ(ホイールも可)。ダブルクリックで初期値
- パソコンのキーボード(A W S E D ...)でも弾ける
- 未実装: MIDI LEARN、プリセット、BELL 以外の音、CHOIR 以外の夢
- 色は Source/PluginEditor.cpp の上の一覧、設定の一覧は Source/Params.h

## Windows 版の作り方 (GitHub のブラウザ操作)
1. github.com で右上の「+」→ New repository → 名前 `MADOROMI` → **Private** を選んで Create
2. 「uploading an existing file」を押し、zip を展開した中の `CMakeLists.txt` `README.md` `Source` `tests` をドラッグして Commit changes
3. Add file → Create new file → 名前の欄に `.github/workflows/build.yml` と入力
4. zip の中の同じファイル(見えないときはエクスプローラーの「表示」→「隠しファイル」)をメモ帳で開き、中身を全部貼って Commit changes
5. 上の Actions タブ → 緑のチェックが付いたら、その行を開き、下の MADOROMI-windows をダウンロード
6. `MADOROMI.exe` はそのまま起動。DAW では `MADOROMI.vst3` フォルダを `C:\Program Files\Common Files\VST3` に入れて再スキャン
