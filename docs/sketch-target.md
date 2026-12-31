# スケッチ・図面・画像の部分描画

## オフスクリーン描画先

| API | 引数 | 結果 |
|---|---|---|
| 描画先作成 | 幅、高さ | テクスチャID（失敗0） |
| 描画先開始 | ID、背景RGBA（4数値） | 真/偽 |
| 描画先終了 | なし | 真/偽 |
| 描画先画素 | ID、左端、上端、幅、高さ | RGBA8のi32数値ベクトル、失敗は無 |
| クリップ積む | 左端、上端、幅、高さ | 真/偽 |
| クリップ戻す | なし | 真/偽 |
| 多角形塗り | xy平坦配列、RGBA（4数値） | 真/偽 |
| 連続線描画 | xy平坦配列、閉じるか、太さpx、RGBA | 真/偽 |
| ベジェ線描画 | 始点・制御点2個・終点のxy8数値、太さpx、近似許容誤差px、RGBA | 真/偽 |

描画先開始時は背景色で初期化し、カメラは原点・倍率1・回転0になります。終了時に元の描画先、カメラ、viewport、clip状態と通常のGL状態を復元します。常駐する描画先はテクスチャとしてスプライト描画でき、縦反転と透明度を内部で補正します。読み出しと通常のRGBA画像は左上原点・straight RGBA8。描画先内部はpremultiplied alphaです。

ターゲットの各辺上限4096、動的RGBAテクスチャとの合計64 MiB（GPU画素の論理量）。はじむ側の読み出しは一時i32メモリを考慮してRGBAの入力16MiBまで、大画面は矩形ごとに取得します。描画先を使用中の再入・解放・自身への貼り付けは拒否（従来のvoid描画/解放APIは何もしない）。イベント処理とfullscreen変更は終了後に行ってください。同一SDL OpenGLコンテキストでの機能で、別のGUIコンテキスト/Metalへの直接共有ではありません。

clip pushは親との共通部分だけを残し、最大32階層。カメラ変換の影響を受けない論理pxです。従来のclip開始/終了はクリップの置換/解除と同時にstackを空にします。

多角形は穴なし・単純形状（凹形状可）を最大1024頂点まで三角形化。自己交差、重複辺、退化、過大な計算量は拒否します。連続線は最大4096頂点、1px相当のalphaフェザー付き、butt cap・有界miter。180°逆行の継ぎ目は拒否。3次Bezierは画面pxで指定する0.05〜4pxの許容誤差で適応分割し、深さ16または4096点を超えれば拒否。太さはズームに関係ない論理pxです。複雑な曲線図形の穴や正確なCAD拘束、全フォントのシェーピング、塗り多角形のMSAAを保証するAPIではありません。

## systemのread leaseから画像を作る（任意依存）

hajimu_system の公開 [buffer ABI v1](https://github.com/ReoShiozawa/hajimu_system) が必要です。ヘッダ宣言を system の6f94be5から同梱し、パッケージ自体の実行コードは含めません。

| API | 引数 |
|---|---|
| RGBAバッファ画像作成 | **読み込み済み**system .hjpへのパス、共有バッファID |
| RGBAバッファ領域更新 | 同パス、テクスチャID、左端、上端、共有バッファID |

共有バッファはu8のrank3、形状[h,w,4]、密な行優先stride。転置や非連続viewを誤解釈せず拒否します。まず通常の「取り込む」でホストにsystemを読み込ませてください。この2APIは任意のコードを新しくロードする機能ではありません。ロード済みmoduleだけをRTLD_NOLOAD/GetModuleHandleExで参照し、ABI・サイズ・shape/stride・型を検証。read leaseのpointerをGPU転送に渡し、終了前に必ずreleaseします。Value配列への展開・中間画像ファイルの生成が不要です。GPUへのコピーそのものは行われます。

## 検証

    cmake -S . -B build -DENGINE_GL_TESTS=ON -DHAJIMU_INCLUDE_DIR=/path/to/hajimu/include
    cmake --build build
    ctest --test-dir build --output-on-failure
    hajimu tests/sketch_target.jp
    # system ABI v1 providerを正式なビルドから用意し、build/system-lease-fixture.hjp として配置してから
    hajimu tests/system_lease_rgba.jp

native回帰はFBOの色・透過合成、上下、入れ子clip、凹多角形、曲線、フェザーalpha、旧ID・範囲制限と状態復元を確認します。lease回帰は未ロードmodule拒否、stride検証、lease解放後の元buffer編集、画像生成・小領域のGPU更新画素を確認します。

## 別GUIの描画ループから使う

オフスクリーン作成(幅,高さ) は非表示の専用SDLウィンドウとGLコンテキストを作成（成否は真/偽）します。コンテキスト有効化() で自分の描画先を明示してから描画や画素取得を行ってください。ウィンドウ表示設定(真/偽) で表示切替できます。GUIで別途入力イベントを処理する場合は通常のSDL更新ループは不要です。

はじむのi32 RGBAベクトルを経由し、呼出側GUIコンテキストへ戻して表示できます。macOSのCocoa/CGLによるnative context切替がSDLのcurrent情報に反映されない場合も実CGL contextを照合して強制再bind。誤ったcontextの資源変更を拒否します。破壊時には自分のGL資源を解放し、呼出時の別コンテキストを復元、所有SDL subsystem参照だけを返します。別のGLコンテキストにテクスチャ名を直接渡さないでください。
