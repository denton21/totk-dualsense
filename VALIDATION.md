# Проверка отдельного мода 3.3.0-beta.1

## Public release checks

- All 14 standalone core test executables passed, including catalog LF/CRLF and invalid-schema checks.
- Rebuilt public DLLs without local debug paths; verified the resulting binaries on an isolated original executable.
- Passed system version forwarding, unsupported-executable rejection, `Enabled=0`, original-executable selftest and loader probe.
- All 12 game hooks and two SDL import hooks activated on the supported fingerprint.
- The full in-game/physical regression pass remains pending; these checks do not prove every effect feels correct.

Проверенная конфигурация: Windows x64, оригинальный TotK PC Recomp 0.3.1 / runtime `ab1dee5bdb9089399b2000880eaa8f702a846f89`, игра 1.4.3, SDL 3.4.18, DualSense по USB.

## Подтверждено

- SHA-256 тестового и восстановленного основного exe совпадает с исходным: `fcf9acd58d940c6c70a0ade0c77075470267ee24ccd9170757a2b360e23d5aeb`.
- Proxy `version.dll` перенаправляет запросы версии настоящей SDL: 3.4.18.0.
- Неподдерживаемый exe отклоняется до установки перехватов.
- На поддерживаемом exe установлены 12 игровых и два SDL-перехвата; статус `ACTIVE` записан в лог.
- В ручном запуске тестовой папки загрузились 2914 отпечатков звуков; зафиксированы 1787040 USB-кадров и 116113 кадров ненулевого исходного звука динамика. Это подтверждает программный вывод, но не заменяет проверку ощущений.
- После установки в основную папку: `--selftest` и `--probe-loader` прошли с нулём ошибок.
- Все 352 файла основного профиля сохранили свои SHA-256, `totk.ini` также сохранил исходную SHA-256. Проверено до миграции, после копирования и после встроенных проверок.
- Предыдущий изменённый exe сохранён в отдельной резервной копии миграции; игровой exe и пользовательские данные не входят в релизный архив.

## Ещё не подтверждено

- Полный игровой прогон всех эффектов после переноса на DLL.
- Повторная физическая калибровка на DualSense для новой упаковки.
- Другие exe, версии SDL, Bluetooth, совместная загрузка с другим `version.dll`.
- Полная реализация и игровые проверки запланированных стадий транспорта, стихий и всех мудрецов.

Подтверждённая загрузка мода не означает, что все эти пункты завершены.
