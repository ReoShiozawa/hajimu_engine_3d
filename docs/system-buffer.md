# systemのネイティブ共有bufferを3Dへ転送する

公開system buffer ABI v1のread leaseを使い、数値ベクトルのValue列への変換や中間ファイルを作らずGPUにデータを渡せます。systemパッケージの実行コードは同梱しません。宣言だけを同じABI版（system 6f94be5）から同梱しています。

まずホストの通常の「取り込む」でsystemを読み込み、対象のはじむプラグインとOpenGLコンテキストを準備します。

| API | 引数 | 入力のshape/dtype | 戻り値 |
|---|---|---|---|
| バッファメッシュ作成 | system .hjp path、頂点buffer ID、三角形buffer ID | f32[n,10]、u32[m,3] | メッシュID、失敗0 |
| バッファ頂点範囲更新 | system path、mesh ID、先頭頂点、buffer ID | f32[n,10] | 真/偽 |
| バッファ三角形範囲更新 | system path、mesh ID、先頭三角形、buffer ID | u32[m,3] | 真/偽 |
| バッファUV接線更新 | system path、mesh ID、先頭頂点、buffer ID | f32[n,6] | 真/偽 |

頂点の10数値は x,y,z,nx,ny,nz,r,g,b,a。各三角形は0起点の頂点index3つ。UV接線の6数値は u,v,tx,ty,tz,符号（±1）。いずれもネイティブendianで連続した行優先shape、アラインメント、dtype、stride、要素数を確認します。非連続view、転置、逆endian、不正な値やindex、範囲・予算超過は拒否します。system側に任意の変換/複製を行わせてから呼べます。

各APIは既にロードされたmoduleだけを RTLD_NOLOAD/GetModuleHandleEx で参照します。新規のnative libraryを独自に実行しません。ホストが承認したmoduleのABI v1シンボルからleaseを取得し、GPU転送が完了した時点でreleaseしてmodule参照を返します。providerが保持するstorageを変更したり、lease経過後のポインタを保持したりしません。既存メッシュAPIがCPUでの面選択用コピーを所有します。小メッシュの16bit indexはGPU用に詰め直します。このため全経路のゼロコピーやGPUメモリ共有ではありません。

## 検証

    cmake -S . -B build -DENGINE_GL_TESTS=ON -DHAJIMU_INCLUDE_DIR=/path/to/hajimu/include
    cmake --build build
    ctest --test-dir build --output-on-failure
    # ABI v1のsystem .hjpを正式なビルドから用意して build/system-lease-fixture.hjp として配置
    hajimu tests/system_lease_mesh.jp

テストはホストがsystemをロードする前の拒否、shape/stride・endian拒否、共有bufferからのGPU描画・画素取得、lease後の元buffer編集、頂点の40B部分送信、UV接線・三角形更新後のGPU ID判定まで確認します。
