# ENG-3 — управляемые UPnP / NAT-PMP

Решение владельца: 2026-11-30. Реализация: 2026-12-01, локальная ветка ENG-3,
без push и публикации артефактов.

## Поведение

- В C API добавлено хвостовое поле `uint32_t enable_port_mapping`, default 1.
  Старые размеры config сохраняют default true; поля читаются по `struct_size`.
  Android JNI/Kotlin и JVM JNA/Kotlin передают `enablePortMapping`, default true.
  JNA 64-bit config увеличен с 96 до 104 байт; существующие offsets сохранены.
- `listen_port` / `listenPort` теперь задаёт порт BitTorrent. Раньше это поле
  управляло HTTP, а BitTorrent всегда получал `0.0.0.0:0,[::]:0`.
  HTTP по-прежнему ограничен 127.0.0.1; его собственный порт берётся из stream URL.
- При 0 Kotlin-обёртка выбирает порт один раз, сохраняет в
  `dataDirectory/nuvio-engine-state/listen-port`, читает и передаёт его в native
  при следующих стартах. Прямые C-клиенты получают аналогичное сохранение внутри
  backend. Явный порт заменяет сохранённый. Повреждённый state не вызывает новый
  случайный выбор; retries и system-port fallback libtorrent выключены.
- При false libtorrent получает `enable_upnp=false` и `enable_natpmp=false`.
  IPv4/IPv6 wildcard listening BitTorrent сохранён.
- `portmap_alert` отслеживает автоматические пробросы libtorrent. Shutdown
  вызывает `session.delete_port_mapping` для наблюдаемых handles, выключает оба
  mapper service для очистки ещё не завершённых mapping, затем оставляет сетевой
  поток работать до 2 секунд для ответов роутера. Поздние success alerts тоже
  вызывают delete. Повторный stop идемпотентен.
- Для смены порта приложение закрывает старый engine, затем создаёт новый.
  Backend запрещает параллельные сессии с одним каталогом state в процессе:
  lease освобождается после уничтожения libtorrent session, поэтому создание
  новых mapping не обгоняет очистку старых. Межпроцессное совместное использование
  одного dataDirectory не поддерживается.

## Проверки

- Host C++: **136 tests, 0 failures**, C API smoke — PASS;
  `ctest --preset dev`: 2/2, 80.75 s.
- Хостовая сборка использует исходный pin libtorrent 2.0.12 и установленный
  OpenSSL 3.5.9. Изначальная попытка с системным OpenSSL 4.1.0 выявила существующую
  несовместимость libtorrent (прямой доступ к opaque ASN1_STRING); исходники
  зависимостей не менялись. Успешная конфигурация:

```sh
cmake --preset dev -DNUVIO_ENGINE_ENABLE_LIBTORRENT=ON \
  -DOPENSSL_INCLUDE_DIR=/usr/include/openssl-3 \
  -DOPENSSL_SSL_LIBRARY=/usr/lib64/libssl.so.3 \
  -DOPENSSL_CRYPTO_LIBRARY=/usr/lib64/libcrypto.so.3
cmake --build --preset dev -j 6
ctest --preset dev
```

- JVM: **24 tests, 0 failures, 3 skipped** (опциональные native integration).
  На машине отсутствует JDK 17, поэтому только для запуска проверки использован
  временный Gradle init script с `kotlin.jvmToolchain(21)` и установленный JDK 21;
  конфигурация toolchain JVM-модуля в репозитории не менялась.
- Дополнительная попытка CTest без libtorrent дала семь backend-dependent
  integration failures из существующего disk-cache integration набора;
  полный прогон с включённым backend выше проходит.
- Android: **7 unit tests, 0 failures**, включая новый тест persistence;
  `:engine:testReleaseUnitTest :engine:assembleRelease` — BUILD SUCCESSFUL.
  Чистая первая сборка заняла 12m 35s, финальная проверка текущих исходников — 18s.
  Использованы pins из BUILD.md: NDK 29.0.14206865, CMake 4.1.2,
  OpenSSL 3.5.9, libtorrent 2.0.16, JDK 21 / Kotlin JVM target 17.
- `scripts/verify-android-aar.sh` — PASS на окончательном сохранённом AAR:
  четыре ABI, 16 KiB ELF alignment, JNI/C exports, private OpenSSL linkage,
  разрешённые system dependencies и bundled licenses.
- `git diff --check` — PASS.

## Артефакт

Сохранён локально (ignored, не включён в commit):
`docs/reports/ENG-3-artifacts/nuvio-engine-android-eng3.aar`.

SHA-256: `4bdbf029cb6c6113c317e47ae97ebed274041479d61c58248b2c08504c26f0a5`.
Размер: 16669251 байт. Итоговая верификация: 2026-12-02.
Сборка одного AAR выполнена по добавленной в BUILD.md инструкции для development
проверки, без требования двух одинаковых SHA. Ничего не публиковалось.
Краткие логи и полный список native tests сохранены рядом с AAR.



C++ regression tests используют тот же lifecycle удаления с fake callback и
fake router table: повторное чтение saved port сохраняет один ключ правила,
shutdown удаляет handles, late success удаляется, смена порта упорядочена после
stop, lease запрещает overlapping replacement. Тест настроек проверяет оба
протокола, wildcard listen address и отсутствие random fallback. Интеграционный
C API тест создаёт/останавливает реальные сессии и проверяет persistence и lease.
Kotlin-тест проверяет application-side сохранение, повторное чтение и явную смену.

Физический роутер не использовался. Удаление на недоступном роутере best effort:
таймаут ограничивает ожидание, но не гарантирует подтверждение удаления.
Аварийное завершение процесса не может выполнить shutdown.
