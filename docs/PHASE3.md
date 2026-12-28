# WH-1000XM6 補正と試聴

Musicを再生して build/Auralis.app を開く。起動時は「8030A ＋ WH-1000XM6（ANCオン）」、プリアンプは−6 dB。Sony側はANCオン、EQオフを想定。出力機器やANC状態を自動識別する機能はない。別機種では「8030A（補正なし）」を選ぶ。旧バージョンと同時起動はできない。

- 「8030A（補正なし）」と「8030A ＋ WH-1000XM6（ANCオン）」で補正だけを切り替える。曲の音量と音色が変わる。プリアンプは共通で、知覚音量の自動一致は行わない。
- 「バイパス」は畳み込みと補正の両方を外す。終了するとプリアンプも外れてMusicの通常音量に戻る。
- ターミナルからの比較はメニューバー版を終了し、Musicを再生して `./probe.sh xm6 40`。8秒、24秒、8秒の順に補正オフ・オン・オフ。終了後は再生を続ける。

## 測定条件と仮定

[Kuulokenurkka](https://kuulokenurkka.com/en/review-sony-wh-1000xm6/)のIEC 711互換、KB501X耳介で測定されたANCオンの[L](https://kuulokenurkka.squig.link/data/WH-1000XM6%20(ANC%20ON)%20**%20L.txt)と[R](https://kuulokenurkka.squig.link/data/WH-1000XM6%20(ANC%20ON)%20**%20R.txt)を使用。[AutoEqの索引](https://github.com/jaakkopasanen/AutoEq/blob/master/measurements/Kuulokenurkka/name_index.tsv)で条件を照合。測定時のコーデック、個体、装着と手元の条件は同一と仮定できない。

元のCalypso BRIRはKEMAR 45BAで取得した両耳信号。そこに既に含まれる耳の利得を維持するため、ヘッドホン単体の平滑化したカプラ音圧を帯域内で平坦に近づける。Harmanターゲットの追加やBRIR自体の逆補正は行わない。測定器の耳介・マイク位置は異なるため、同一個体・同一治具の伝達関数を使った校正には相当しない。

左右の測定をdB平均し1 kHzを基準にする。左右の個体差を転写せずBRIRのITD・ILDを保つため、左右独立のフィルターに同じ係数を設定した。対数周波数上のガウス平滑化幅は1/3オクターブから2/3オクターブ。基準レベル+4 dBはカットとブーストの配分を決める設計値。相対振幅aに対し正則化逆特性 (1+λ)a/(a²+λ)、λ=0.035 を使い、−10〜+4 dBで制限。5.5〜11.5 kHzで補正を弱め、以降は0 dB。実ケプストラムで最小位相化した約90 msのFIRをBRIRの出力後に適用。実測の位相は含まない。80 msで切替。グラフの予測値はカプラ上の計算値で、頭外定位や耳元の実測結果ではない。

## 再生成と試験

初回は `make prepare && make`。既存のPython環境では以下を実行する。

```sh
build/env/bin/python xm6.py --download
build/env/bin/python plot_xm6.py
make
make check
build/env/bin/python check_mimo.py build/XM6-*.fir
./probe.sh xm6test
```

ログの検算には `build/env/bin/python check_room.py build/xm6Test.log build/xm6Music.log` を使う。mode 0はバイパス、1はBRIRのみ、2はBRIR＋XM6、−1は切替を含む区間。
