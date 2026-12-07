# ENG-TAGS · Android-релиз v0.1.8-plasma.1

Релиз [v0.1.8-plasma.1](https://github.com/plasma-media/nuvio-engine/releases/tag/v0.1.8-plasma.1) опубликован с коммита `f8d456bc96485812d26553fce069a483bc4d0015`. [CI на main](https://github.com/plasma-media/nuvio-engine/actions/runs/47787672703) и [релизный workflow](https://github.com/plasma-media/nuvio-engine/actions/runs/47791898352) прошли. Две чистые релизные сборки дали одинаковый SHA-256.

`sha256sum -c nuvio-engine-android-0.1.8-plasma.1.aar.sha256` подтвердил хеш скачанного AAR.

| AAR | SHA-256 |
| --- | --- |
| `nuvio-engine-android-0.1.8-plasma.1.aar` | `09f38c28060c1f4ca798c680144cfcefcb3833635377a4d21ec993ce73f27c1e` |
| `nuvio-engine-android-0.1.8.aar` | `bbd8fb91105378bf7d72766e5719229fb57bc8a390523cf60f6dbcca3621991e` |

При сравнении содержимого AAR различия ограничены четырьмя `libnuvio_engine.so`. Контрольная сборка того же коммита с версией `0.1.7` отличается от старого AAR только GNU build ID каждой библиотеки. Релизный AAR содержит `0.1.8-plasma.1` для всех четырёх ABI. Дизассемблирование JNI на x86_64 подтвердило, что `NuvioEngine.version` получает эту строку из `nuvio_engine_version_string()`. Проверка версии проводилась по бинарнику, без запуска на Android-устройстве.

Старый тег и [релиз v0.1.8](https://github.com/plasma-media/nuvio-engine/releases/tag/v0.1.8) доступны.
