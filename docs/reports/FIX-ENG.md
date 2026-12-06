# FIX-ENG — правки по REV-ENG-1-3 и выпуск AAR через GitHub Release

Дата: 2026-12-07. Репозиторий `plasma-media/nuvio-engine`. Ветка `alternativniy/fix-eng-review-fixes`
(от `alternativniy/review-eng-1-3`), влита в `main` через `git merge --no-ff` (вместе с коммитами ревью).

## Релиз

- URL: https://github.com/plasma-media/nuvio-engine/releases/tag/v0.1.8
- Тег `v0.1.8` → коммит `e9184009a7f0214aec1091546cb69383c1c1f79a`
- `nuvio-engine-android-0.1.8.aar`, 41 824 753 байт
- **SHA-256: `bbd8fb91105378bf7d72766e5719229fb57bc8a390523cf60f6dbcca3621991e`**
- Скачанный AAR: `sha256sum -c` OK; побайтно равен локальной сборке; две сборки в CI и четыре локальные
  (две копии SDK по разным путям) дали тот же SHA; `verify-android-aar.sh` на скачанном файле — exit 0.
- Assets: AAR, `.sha256`, `build-results.json`, `NUVIO_ENGINE_LICENSE.txt`, `NUVIO_ENGINE_THIRD_PARTY_NOTICES.md`,
  `LIBTORRENT_LICENSE.txt`, `TRY_SIGNAL_LICENSE.txt`, `OPENSSL_LICENSE.txt`, `BOOST_LICENSE_1_0.txt`.

## По пунктам

| # | Находка | Вердикт | Что сделано |
| --- | --- | --- | --- |
| 1 | F1 (P1): тесты не ловят потерю снятия проброса | закрыто | seam `LibtorrentTestHooks` (подстановка `portmap_alert`/`portmap_error_alert`, запись `delete_port_mapping`), тесты `tests/port_mapping_backend_test.cpp` на настоящем `LibtorrentBackend`. M1 и M2 убиты (по 9 FAIL в прогоне на тот момент: 8 новых тестов + старый литерал версии). |
| 2a | F2: `close` всегда ≥ 2 с | закрыто | проброс выключен → ожидания нет; включён → минимум 200 мс, выход после подтверждения всех UPnP-удалений, потолок 2 с. NAT-PMP успех удаления не сообщает (проверено по `natpmp.cpp` 2.0.16), его не ждём. |
| 2b | F3: «медиа» по 19 расширениям | закрыто | bridge понижает только известные вспомогательные (субтитры, картинки, чек-суммы); всё остальное, включая неизвестное расширение, получает полный план. Список playable (выбор файла) расширен: `.m2ts .mts .vob .m4a .3gp .opus .mka` и др. (`.ts` уже был). Fallback по MIME/сигнатуре не делал: при подготовке потока байтов файла ещё нет, а правило «неизвестное = медиа» покрывает тот же случай. |
| 2c | F6: toggle `enablePortMapping` | JNA закрыт, JNI нет | `JnaPortMappingConfigTest` (мутация «всегда 1» убита). JNI-строка `jni_bridge.cpp` и передача в Android `NuvioEngine.kt` без теста: `NativeBridge` — `object` с `external`, без устройства/эмулятора не подменяется. |
| 2d | F7: очистка anchors при `remove_torrent` | закрыто | тест «removing a torrent drops the anchors of all its live streams»; мутация M10 убита. M9 (почти эквивалентная) не трогал. |
| 2e | F11: литерал `2.0.12.0` | закрыто | ожидается `LIBTORRENT_VERSION`; host-тесты на 2.0.16 добавлены в CI. |
| 3a | F10: `/home/alternativ` в verify | закрыто | общий шаблон (`/home /Users /runner /tmp /mnt /var/folders`, `.cxx`), исключён только баннер линкера NDK. |
| 3b | F9: занятый порт молчит | закрыто | `listen_failed_alert` → событие `torrent_error` с пустым torrent id «BitTorrent listen port N is unavailable: …», одно на порт и тип сокета. Движок не падает: исходящие загрузки работают. Тест с реально занятым портом, мутация убита. |
| 3c | F8: OpenSSL 3.5.9 | закрыто | 3.5.10, SHA-256 `809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03` (совпал с digest GitHub release), патч buildinfo применяется, сборка проходит. |
| 4 | F4/F5: CI и воспроизводимость | закрыто | `grep -E` вместо `rg`; триггеры push main / PR / dispatch / `v*`; job host-tests; `build-results.json` хранит git SHA и dirty. |
| 5 | Release workflow | сделано | `.github/workflows/release.yml`: тег `v*` на коммите из `main`, две сборки, assets: AAR, `.sha256`, `build-results.json`, лицензии из `classes.jar/META-INF`. |

## Замер close (пустой движок, host, libtorrent 2.0.16, Release)

`docs/reviews/REV-ENG-1-3-evidence/close_time.cpp`, `nuvio_engine_destroy`:

| `enable_port_mapping` | до | после |
| --- | --- | --- |
| 0 | 2014, 2005 мс | 0, 0, 0 мс |
| 1 | 2031, 2008 мс | 201, 220, 239 мс |

Компромисс: если проброс включён, ни одного успеха ещё не было и роутер отвечает позже 200 мс после close,
явного `delete_port_mapping` не будет; остаются удаление самим libtorrent при выключении мапперов и аренда.
На реальном роутере и устройстве не проверялось.

## Версия и тег

Тег `v0.1.8` — следующий по схеме (upstream-теги `v0.1.0`…`v0.1.7` уже в форке). Версия из тега идёт в имя
файла и заголовок релиза; строка версии внутри библиотеки осталась upstream `0.1.7` (так было описано в
BUILD.md). Риск: upstream может выпустить свой `v0.1.8`; при синхронизации тегов будет конфликт имён.

## CI: история прогонов

| Run | Коммит | Итог | Причина / исправление |
| --- | --- | --- | --- |
| 47698402895 | 623bdcd | failure | Maven Central HTTP 429 → повторы Gradle |
| 47699187625 | 6d88fbe | failure | образ runner задаёт `ANDROID_NDK_HOME` на другой (удалённый) NDK → пин в скрипте |
| 47701281319 | 302af72 | success | две сборки равны, но SHA `f7d78d7a…` ≠ локальному `5b3cc28b…`: отличались только 20 байт GNU build-id (путь NDK в debug info) → prefix-map |
| 47707757311 | e918400 | success | две сборки `bbd8fb91…`, равны локальным |
| 47711716014 | e918400 (тег `v0.1.8`) | success | CI по тегу |
| 47711716096 | e918400 (тег `v0.1.8`) | success | Release Android AAR |

## Команды и коды выхода

| Команда | Код |
| --- | --- |
| `cmake -S . -B <b> -G Ninja … -DFETCHCONTENT_SOURCE_DIR_NUVIO_LIBTORRENT=<2.0.16 + патч>`; `cmake --build <b>` | 0 |
| `<b>/tests/nuvio_engine_tests` (152 PASS, 0 FAIL); `<b>/tests/nuvio_engine_c_api_smoke` | 0; 0 |
| локальный повтор команд job `host-tests` (`ctest --test-dir …`) | 0 |
| `platform/jvm: ./gradlew --offline --no-daemon -I init21.gradle test` | 0 (мутация «enablePortMapping = 1» → BUILD FAILED) |
| `ANDROID_HOME=~/Android/Sdk python3 scripts/build-android-aar.py --require-clean --work … --output …` | 0, две сборки `bbd8fb91…` |
| то же с копией SDK по другому пути | 0, две сборки `bbd8fb91…` |
| `gh run watch 47707757311 --exit-status` | 0 |
| `git tag -a v0.1.8 e918400…`; `git push origin v0.1.8`; `gh run watch 47711716096 --exit-status` | 0 |
| `gh release view v0.1.8`; `gh release download v0.1.8`; `sha256sum -c nuvio-engine-android-0.1.8.aar.sha256` | 0 |
| `cmp` скачанного AAR с локальным; `scripts/verify-android-aar.sh <скачанный>` | 0; 0 |

## Не проверено

- Реальный роутер (фактическое снятие проброса), устройство/эмулятор, реальный swarm.
- Android Kotlin unit tests (`:engine:testReleaseUnitTest`) не запускались ни локально, ни в CI.
- Сборки Apple/Linux/Windows (libtorrent 2.0.12) не собирались.
- `actions/checkout` и `setup-java` v4 дают предупреждение о Node 20; обновление не делал.

## Замечания

- Локальная ветка `main` в `/mnt/sdc1/Projects/nuvio-engine` не двигалась (мерж делался в detached HEAD этого
  worktree и пушился в `origin/main`): там нужен `git pull --ff-only`.
