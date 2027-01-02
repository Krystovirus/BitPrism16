> **0.3.2 Restored** | [Private build, installation, firmware and tests](../RESTORED-RU.md). The historical Stage 3B notes below describe the base release.

# Stage 3B • Установка / Installation

**Сначала сохраните игровые данные.** Публичная Stage 3A и тестовые сборки
Stage 3B использовали разные ключи подписи. Android не заменяет приложения
с одинаковым ID (`com.bitprism16`), но разными сертификатами. Такая ошибка
не означает, что требуется немедленно удалить старую версию.

1. Не удаляйте старое приложение и не очищайте его данные, пока у вас нет
   проверенной копии сохранений. Папка с ROM сама по себе не является
   резервной копией сохранений приложения.
2. Если уже используете Stage 3A, безопаснее попробовать Stage 3B в отдельном
   эмуляторе Android или на другом устройстве. Если способ экспорта на вашем
   устройстве не подтверждён, оставьте старую установку на месте.
3. Проверьте APK по SHA-256 из того же релиза. Подпись можно посмотреть через
   Android SDK: `apksigner verify --print-certs file.apk`.

**Back up and verify saves first.** The public Stage 3A used a different signer
from the Stage 3B test series. Android rejects in-place upgrades when the
package ID matches but the signing certificates differ. Do not clear storage
or uninstall the old version while it holds your only copy of a save. ROM
folders are not necessarily save backups. Prefer another Android device or
emulator for testing if no verified backup/export is available. Compare the
APK with the release SHA-256 and published certificate fingerprint.

Public Stage 3A certificate SHA-256:
`32b8c1c8a62dcbd2b2cd6ba8e86b65950af5d1147dcfd8ef2786bcba80d188fb`.
The actual Stage 3B release fingerprint and APK digest belong in the release
checksums; do not identify a build by its filename alone.

Release variant: `:app:assemblePrerelease` (non-debuggable, QA/test signing
configuration). A developer rebuilding locally uses their own signing
certificate, not the distribution certificate. No keystore is included.
The signing key for this prerelease is not asserted to be the future production
key. Do not rely on an in-place upgrade path from this experimental build.
