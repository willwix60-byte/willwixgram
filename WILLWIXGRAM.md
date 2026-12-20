# Willwixgram (PC Desktop Fork of Telegram Desktop)

Нативный C++/Qt форк `telegramdesktop/tdesktop` с родным интерфейсом Telegram Desktop и встроенными возможностями **Willwixgram**:

- **Отдельная нативная вкладка `Willwixgram`** в **Настройки → Willwixgram** (с поиском по настройкам).
- **Liquid Glass**: системный слой Windows 11 DWM (`Acrylic` / `Mica` / `Mica Tabbed`), скругление и цветная рамка окна, настраиваемое размытие, рефракция, блики граней, хроматическая кромка, прозрачность окна и 5 готовых пресетов.
- **Живые обои**: 5 встроенных процедурных шейдеров (`Aurora Liquid`, `Obsidian Plasma`, `Cyber Nebula`, `Liquid Prism`, `Matrix Horizon`) + загрузка своих `.gif` / `.webp` / `.png` / `.jpg`, параллакс от мыши, скорость, яркость, размытие и FPS.
- **Настройка анимаций и Motion Blur**: глобальный перехват кривых `anim::` (Apple Spring, Fluid Silk, Snappy Pro, Bouncy, Linear, Custom Cubic-Bezier), ускорение/замедление (`25%–250%` и Slow-Mo `1x–5x`), и velocity-based направленный Motion Blur при скролле чатов.
- **Плагины (exteraGram-формат) + Каталог плагинов на VPS**:
  - Нативные `.wwgplugin` (JSON + команды/трансформы + автогенерация UI настроек — работают без Python).
  - Python `.plugin` в формате exteraGram (`BasePlugin`, `create_settings()`, `on_send_message_hook`, `HookResult`, `HookStrategy`).
  - Встроенный **Каталог плагинов (VPS)** с URL по умолчанию `http://84.201.171.228:4789/catalog.json` (меняется в UI), проверкой SHA-256 и установкой/обновлением в 1 клик.

---

## 1. Сборка `Willwixgram.exe` через GitHub Actions

1. Создай новый пустой репозиторий на GitHub (например `willwixgram`).
2. Запушь локальную папку `willwixgram`:
   ```powershell
   cd c:\Users\koloa\Downloads\customth\willwixgram
   git checkout -b main
   git add .
   git commit -m "Willwixgram v1.0.0: Liquid Glass, Live Wallpapers, Motion Blur, Animations, Plugins & VPS Catalog"
   git remote set-url origin https://github.com/<ТВОЙ_ЛОГИН>/willwixgram.git
   git push -u origin main
   ```
3. В настройках репозитория GitHub (**Settings → Secrets and variables → Actions**) добавь свои ключи с https://my.telegram.org:
   - `TDESKTOP_API_ID`
   - `TDESKTOP_API_HASH`
4. Открой вкладку **Actions → Willwixgram Windows x64 Build → Run workflow** (`Release`).
5. После завершения скачай артефакт **`Willwixgram-win64-Release`** (`Willwixgram-win64-portable.zip`, ~80–130 МБ) и запусти `Willwixgram.exe`.

---

## 2. Выкладка каталога плагинов на твою VPS (`84.201.171.228:4789`, отдельно от DSgram)

Все исходники плагинов лежат в `catalog-server/plugins/`. Каталог крутится отдельным systemd-сервисом `willwixgram-catalog` в `/opt/willwixgram-catalog` на порту `4789` и никак не связан с `dsgram`.

1. Чтобы пересобрать `catalog.json` с актуальными SHA-256 хэшами:
   ```powershell
   node catalog-server/build-catalog.mjs
   ```
2. Чтобы обновить каталог на `84.201.171.228` (поддерживает `D:\telegramdst\tools\ssh_proxy.py` при запущенном Zapret):
   ```powershell
   powershell -ExecutionPolicy Bypass -File catalog-server\deploy-to-vps.ps1
   ```
3. Каталог доступен по адресу:
   `http://84.201.171.228:4789/catalog.json`
   (этот URL уже прописан в Willwixgram по умолчанию).

Чтобы добавить новый плагин для всех пользователей — просто положи `.wwgplugin` или `.plugin` в `catalog-server/plugins/` и снова запусти `deploy-to-vps.ps1`.
