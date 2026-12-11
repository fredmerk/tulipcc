# Compiler Tulip CC sous Windows

Ouvrir **tulipcc.code-workspace** à la racine. **Tulip CC** est le projet ESP-IDF ;
**Sources** donne accès au dépôt complet.

## Utilisation

### Lanceurs VS Code

Dans **Exécuter et déboguer** (**Ctrl+Maj+D**), sélectionner un lanceur puis
cliquer sur le triangle vert ou appuyer sur **Ctrl+F5** :

| Lanceur | Action |
| --- | --- |
| **Tulip: compiler TULIP4_R11** | Prépare l'environnement et compile le firmware. |
| **Tulip: compiler et flasher TULIP4_R11** | Demande le port COM, compile puis flashe la carte connectée. |
| **Tulip: simuler Windows** | Compile et lance Tulip Desktop pour Windows. |

Dans le workspace à deux dossiers, les lanceurs sont associés au dossier
**Sources**. Ils exécutent les scripts dans un terminal ; ils ne proposent
pas encore de débogage matériel ni de points d'arrêt.
Les mêmes actions sont disponibles via **Terminal > Exécuter la tâche**.

Pour le flash, saisir par exemple `COM3` ou laisser vide pour la détection
automatique ESP-IDF. Le flash concerne le firmware ; les exemples de
`tulip/fs/` nécessitent leur transfert séparé sur le système de fichiers.

En ligne de commande :

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Flash -Port COM3
```

### Compilation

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

### Simulateur Windows

Le lanceur **Tulip: simuler Windows** compile le port natif `tulip/windows`
avec le GCC/Make portable du workspace, puis ouvre Tulip Desktop.
Il utilise Git Bash, Python (avec numpy pour générer les banques de sons),
et SDL2 2.30.9 déjà extrait dans `windows/_sdl/` ou `tulip/windows/_sdl/`.
Il ne nécessite ni Docker ni activation ESP-IDF.

Depuis la racine du dépôt :

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Simulate-Tulip.ps1
```

Ajouter `-BuildOnly` pour compiler sans lancer, ou `-SkipBuild` pour lancer
la dernière compilation. L'exécutable et SDL2.dll sont dans
`tulip/windows/build-standard/`. Les exemples et les fichiers utilisateur
du simulateur sont dans `build-standard/data/Documents/tulipcc/`.
Le lancement actualise les exemples dans `sys/` et conserve `user/`.

Validation : compilation native réussie, fenêtre **Tulip Desktop** ouverte
et réactive. Imports `tulip`, `lvgl` et `amy` vérifiés ;
`numpy.sum(numpy.array([1, 2, 3]))` renvoie `6.0`.
Les essais lancés par l'agent dans son environnement isolé n'ont pas accès
au périphérique audio ; le lancement Windows normal fonctionne.

### Firmware ESP32-S3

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

Avant la première compilation M1-003, renommer le répertoire
`tulip/esp32s3/build/` issu d'un build antérieur, puis relancer le script de
compilation. Les fichiers MicroPython générés auparavant peuvent encore
déclarer le module ULab supprimé.

## Adaptations Windows

Le sous-module MicroPython reste au commit épinglé. La préparation historique
utilisait `tulip/shared/grab_submodules.sh` depuis `tulip/shared`. Les changements
locaux déjà présents de ce script et la copie de mpconfigport.h par le CMake
Tulip sont conservés. Depuis M0, le build Windows natif ne lance plus ce script
et ne modifie pas les sous-modules ; voir [le guide Windows](../docs/WINDOWS.md).

`windows_micropython.cmake` adapte une copie des règles MicroPython générée
dans build : arguments stockés dans des fichiers pour éviter la limite de
longueur Windows, et remplacement du pipeline cat/sed par `windows_qstr.py`.
Les autres systèmes conservent les règles d'origine.

GCC/Make hôte : [w64devkit 2.4.0](https://github.com/skeeto/w64devkit/releases/tag/v2.4.0),
extrait sans installation système. SHA-256 de l'archive locale :
`80678c29a56982d7d3b342f12a0060157df5654c38d82d4adc40704070d6aafb`.

Documentation extension :
https://docs.espressif.com/projects/vscode-esp-idf-extension/en/latest/installation.html
