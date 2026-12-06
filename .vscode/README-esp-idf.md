# Compiler Tulip CC sous Windows

Ouvrir **tulipcc.code-workspace** à la racine. **Tulip CC** est le projet ESP-IDF ;
**Sources** donne accès au dépôt complet.

## Utilisation

La tâche **Tulip: preparer le workspace** s'exécute à l'ouverture : elle active
ESP-IDF et vérifie/recompile mpy-cross depuis les sources du dépôt. Si VS Code
le demande, autoriser les tâches automatiques pour ce dossier.

Appuyer sur **Ctrl+Maj+B** pour **Tulip: compiler TULIP4_R11**. La préparation
est aussi une dépendance de cette tâche : elle fonctionne même si les tâches
automatiques sont désactivées. Aucun terminal préparé manuellement n'est requis.

L'extension **Espressif ESP-IDF 2.3** est configurée dans
`tulip/esp32s3/.vscode/settings.json`. Choisir **Tulip CC** si elle demande un
dossier. **ESP-IDF: Build your project** utilise le même SDK et le mpy-cross local
préparé. Carte : **TULIP4_R11** ; cible : **ESP32-S3**. Le port de flash reste libre.

Les nouveaux terminaux utilisent le profil **Tulip ESP-IDF 5.4.1**.
Depuis la racine, on peut aussi lancer :

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
```

Ajouter `-PrepareOnly` pour seulement vérifier les prérequis.
Les résultats sont dans `tulip/esp32s3/build/`.

## Validation sur ce workspace

Compilation complète réussie avec ESP-IDF 5.4.1 et TULIP4_R11 :
`micropython.bin` (3 348 160 octets), `micropython.elf`, bootloader et table
des partitions générés. Le contrôle de taille IDF réussit avec 10 % de marge
dans la partition applicative. Aucun flash matériel n'a été effectué.
La tâche de préparation seule a également réussi. La génération des définitions
Windows a été comparée au pipeline Bash original : sorties identiques après
normalisation des fins de ligne.

## Isolation

| Élément | Emplacement local |
| --- | --- |
| SDK ESP-IDF 5.4.1 | `.idf/esp-idf-v5.4.1/` |
| Outils Espressif | `.idf/tools/tools/` |
| Virtualenv Python 3.11 | `.idf/tools/python_env/idf5.4_py3.11_env/` |
| GCC/Make hôte portables | `.idf/host/w64devkit/` |
| Compilateur MicroPython hôte | `.idf/mpy-cross/mpy-cross.exe` |
| Caches et fichiers temporaires | `.idf/cache/`, `.idf/tmp/` |
| Composants du projet | `tulip/esp32s3/managed_components/` |
| Firmware et fichiers générés | `tulip/esp32s3/build/` |

Les variables sont définies uniquement dans les processus du projet. Le
IDF_PATH 5.2.2 global est remplacé dans ces processus. Les réglages Windows,
les paramètres utilisateur VS Code et les installations des autres projets
ne sont pas modifiés. Le Git Bash et le Python 3.11 de base déjà installés
sont utilisés ; le virtualenv n'inclut pas les paquets Python globaux.

`.idf/` et les sorties de compilation sont ignorés par Git. Ces outils restent
sur ce PC et ne sont pas transportés par un clone Git. Pour nettoyer une
compilation, utiliser `idf.py clean` dans le terminal du workspace, sans
supprimer `.idf/`.

## Adaptations Windows

Le sous-module MicroPython reste au commit épinglé. La préparation utilise
`tulip/shared/grab_submodules.sh` depuis `tulip/shared`. Les changements locaux
MicroPython de ce script et la copie de mpconfigport.h par le CMake Tulip
sont attendus.

`windows_micropython.cmake` adapte une copie des règles MicroPython générée
dans build : arguments stockés dans des fichiers pour éviter la limite de
longueur Windows, et remplacement du pipeline cat/sed par `windows_qstr.py`.
Les autres systèmes conservent les règles d'origine.

GCC/Make hôte : [w64devkit 2.4.0](https://github.com/skeeto/w64devkit/releases/tag/v2.4.0),
extrait sans installation système. SHA-256 de l'archive locale :
`80678c29a56982d7d3b342f12a0060157df5654c38d82d4adc40704070d6aafb`.

Documentation extension :
https://docs.espressif.com/projects/vscode-esp-idf-extension/en/latest/installation.html
