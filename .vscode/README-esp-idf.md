# Compiler Modula sur TULIP4_R11 sous Windows

Le firmware pris en charge cible la carte ESP32-S3 TULIP4_R11. Le
[simulateur Windows x86-64](../docs/WINDOWS.md) se compile séparément avec
SDL2 et le toolchain MinGW du workspace.

La R11 est la référence produit et temps réel. Le démarrage natif en C initialise la plateforme, le stockage et l’interface. Le profil audio lie la banque NOJU avant de lancer le service audio. Les essais applicatifs sur une carte préparée ne qualifient pas l’installation autonome exigée par [#13](https://github.com/fredmerk/tulipcc/issues/13). Respecter [B3C → B4 → B5](../ROADMAP.md#release-dependencies). Le flash et l’activation exigent deux autorisations distinctes.

## Prérequis tactile

Le GT911 du R11 doit déjà fournir des coordonnées en **1024 × 600**.
Au démarrage, Modula lit la résolution active (`0x8146` à `0x8149`).
Si la lecture échoue ou si la résolution diffère, l’initialisation tactile
échoue avant tout geste. Le firmware ne reprogramme pas le contrôleur.

Sur le R11 testé dans [#30](https://github.com/fredmerk/tulipcc/issues/30),
Fred a préféré le rang 1 en 1024 × 600 au rang 2 sur la mire CAL 09.
Le réglage initial en 1024 × 768 et la correction logicielle historique
décalaient les contacts aux bords. Le rang reste un réglage de la carte.
Vérifier la mire et la persistance après coupure sur chaque nouvelle carte.

## Compilation

Depuis la racine du dépôt, initialiser AMY au commit enregistré puis
compiler le firmware.

```powershell
git submodule update --init -- amy
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
```

Le script produit `modula.bin`, `modula.elf`, le bootloader et la table des
partitions dans `tulip/esp32s3/build/native/`. L'option `-Native` reste
valide pour les commandes des rapports précédents. `-PrepareOnly` active
l'environnement ESP-IDF et vérifie les outils locaux.

L'audio natif, la validation et la qualification sont désactivés par défaut.
Le profil par défaut utilise `BACKGROUND_ONLY`. Les profils de validation
restent soumis aux [conditions de qualification et d'activation](../docs/TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation).
Le script refuse `-Flash`. Les essais sur carte exigent une approbation
explicite et la [procédure de récupération](../docs/M1_012B3C2C_VALIDATION.md#on-demand-recovery).

## VS Code

Ouvrir `tulipcc.code-workspace`. **Sources** contient les tâches et les
lanceurs. **Tulip CC** est le dossier ESP-IDF. **Ctrl+Maj+B** exécute la
tâche **Tulip: compiler TULIP4_R11**. **Tulip: preparer le workspace**
prépare le SDK à l'ouverture et avant la compilation.

L'extension ESP-IDF utilise la configuration native par défaut et
`build/native` dans `tulip/esp32s3/.vscode/settings.json`. Les lanceurs
du workspace compilent dans un terminal. Pour Windows, utiliser
**Tulip: simuler Windows** ou les [tâches de bureau](README-desktop.md).

## Outils locaux

| Élément | Emplacement |
| --- | --- |
| SDK ESP-IDF 5.4.1 | `.idf/esp-idf-v5.4.1/` |
| Outils Espressif | `.idf/tools/tools/` |
| Virtualenv Python 3.11 | `.idf/tools/python_env/idf5.4_py3.11_env/` |
| Caches et fichiers temporaires | `.idf/cache/`, `.idf/tmp/` |
| Composants verrouillés du projet | `tulip/esp32s3/managed_components/` |

Le script active les outils dans le processus courant. Les installations
locales et les résultats de compilation sont ignorés par Git. Les
[instructions historiques](../docs/LEGACY_TULIP_BUILD_MANIFEST.md) conservent
les références, versions d'outils et commandes des anciennes constructions
Tulip à utiliser depuis leurs révisions Git.

Le [toolchain Windows w64devkit 2.4.0](https://github.com/skeeto/w64devkit/releases/tag/v2.4.0)
se trouve dans `.idf/host/w64devkit/`. SHA-256 de l'archive validée :
`80678c29a56982d7d3b342f12a0060157df5654c38d82d4adc40704070d6aafb`.
