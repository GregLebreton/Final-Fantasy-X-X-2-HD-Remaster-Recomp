# Final Fantasy X/X-2 HD Remaster Recomp

Final Fantasy X et X-2 HD Remaster (version PC, Steam ou GOG) recompilés en code natif ARM64
sous forme d’application Android pour un écran unique. La présentation dual-screen optionnelle de l’AYN Thor
reste dans le code source, mais elle est désactivée par défaut.

## Origine et ce fork

Ce projet est une adaptation du [projet Final Fantasy X/X-2 HD Remaster Recomp de RetroWave64](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp), initialement conçu pour les deux écrans de l’AYN Thor. Ce fork, maintenu par `alfred` sur [Gitea](https://git.gregandev.fr/alfred/Final-Fantasy-X-X-2-HD-Remaster-Recomp), cible par défaut un écran Android unique. Le projet original et ce fork sont distribués sous licence MIT ; voir [ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md) et [LICENSE](LICENSE).

Le package actuel est `com.ffxandroid.ggd` (`com.ffxandroid.ggd.ondevice` pour la compilation on-device), version `0.4.0`.

<p align="center">
<img src="docs/images/ffx-title.png" width="49%" alt="Écran-titre de FFX avec Nouvelle partie et Charger une partie">
<img src="docs/images/ffx-cinematic.png" width="49%" alt="Illustration du titre Final Fantasy X HD Remaster">
<img src="docs/images/ffx-cinematic-2.png" width="49%" alt="Générique de fin mentionnant le producteur de son et la musique de Nobuo Uematsu">
<img src="docs/images/ffx-display.png" width="49%" alt="Options Graphiques avec l’affichage Display réglé sur Stretch">
<img src="docs/images/ffx-ingame.png" width="49%" alt="Jeu dans FFX dans une grotte avec la carte visible">
<img src="docs/images/ffx-menu.png" width="49%" alt="Menu du groupe FFX avec les statistiques des personnages et la Sphere Grid">
<img src="docs/images/ffx-saves.png" width="49%" alt="Options Système avec les dossiers de sauvegarde, Import saves et Export saves">
<img src="docs/images/ffx-spherier.png" width="49%" alt="Sphere Grid de FFX montrant Auron et une amélioration de personnage">
</p>

*Captures d’écran de l’application et du jeu : titre, options, sauvegardes, Sphere Grid et scènes de jeu.*

**Android à écran unique :** la présentation du second écran est désactivée par défaut. Pour une compilation de test dual-screen sur Thor, passe `-PdualScreen=true` à Gradle.

**Tu as besoin de ta propre copie du jeu.** Ni ce dépôt ni ses versions publiées ne contiennent ses fichiers : l’application construit le jeu sur ton appareil à partir de tes fichiers.

Cette page est l’accueil du projet : versions de test pour l’instant, version complète plus tard.

**v0.4.0 est une version de test précoce.** Des bugs sont possibles ; sauvegarde souvent. Voir [ce qui reste à tester](#ce-qui-reste-a-tester).

## Installation

1. Copie le jeu depuis ton PC vers un nouveau dossier sur l’appareil ou une carte SD, par exemple `Download/FFX` :
   - `FFX.exe`, `data/FFX_Data.vbf` et le dossier `magicFiles/FFX`
   - `msvcr110.dll`, `msvcp110.dll`, `fmodex.dll`, `fmod_event.dll`, `iggy_w32.dll`

   Pour FFX-2 : `FFX-2.exe`, `data/FFX2_Data.vbf`, `magicFiles/FFX-2` et les mêmes cinq DLL. Tu peux apporter un jeu ou les deux.
2. Installe l’APK depuis la [publication v0.4.0 sur Gitea](https://git.gregandev.fr/alfred/Final-Fantasy-X-X-2-HD-Remaster-Recomp/releases/tag/v0.4.0) ([téléchargement direct de l’APK](https://git.gregandev.fr/alfred/Final-Fantasy-X-X-2-HD-Remaster-Recomp/releases/download/v0.4.0/ffx-recomp-0.4.0-android-arm64.apk)) ou compile ce fork toi-même.
3. Ouvre **FFX/X-2 (builds on device)**, appuie sur le jeu et choisis ce dossier. Puis choisis une option :
   - **Play from here** : le gros fichier reste à sa place et seulement environ 1 Go est copié. Garde le dossier. Une carte ou un lecteur doit être en exFAT et ne doit pas être retiré pendant le jeu.
   - **Copy into the app** : tout est copié, et tu peux ensuite supprimer le dossier.
4. Appuie de nouveau sur le jeu, puis sur **Build**. Cette opération n’est nécessaire qu’une fois et prend environ 4 à 8 minutes par jeu sur un Thor. Laisse l’appareil branché et avec de l’air autour.

Les étapes complètes, les commandes et l'espace nécessaire sont dans [docs/testing.md](docs/testing.md).

**Mise à jour ?** Installe le nouvel APK par-dessus l’ancien avec le même package et la même signature. Les sauvegardes sont conservées. **La désinstallation supprime les sauvegardes.**

**Les points de vie des ennemis n’apparaissent pas sur l’écran du bas ?** Ouvre **Options > Gameplay**, règle **Enemy info** sur **Reveal all**, puis redémarre le jeu. Les nouvelles installations de v0.1.2 l’ont activé par défaut. Cette option concerne l’affichage dual-screen optionnel.

**L’application ralentit ?** Ouvre **Options > Graphics**, règle **Preset** sur **Performance**, puis redémarre le jeu.

Les mises à jour s’installent par-dessus l’ancienne version et conservent les sauvegardes. **La désinstallation les supprime.**

## Ce que tu obtiens

- **Les deux jeux**, en natif, avec les vidéos, les voix et la sauvegarde
- **Turbo** (Select + X), et maintien de R2 pour accélérer les scènes dans FFX
- **Shared AP** pour FFX, désactivé par défaut : tous les membres du groupe gagnent des AP, même sans jouer de tour
- **L’écran du bas de FFX** : ordre des tours, PV et PM, faiblesses et nombres de dégâts dans les combats ; la Sphere Grid, les objets, l’équipement, la personnalisation, les Invocations, le Monster Arena et les Armes célestes en dehors des combats. Il suit l’ennemi visé et possède une seconde disposition de combat, **Spotlight**
- **La carte de FFX sur l’écran du bas**, en grand, avec les coffres du trésor de la zone et une page pour les Al Bhed Primers. La carte et les informations de combat de l’écran du haut peuvent être masquées, et tu choisis les pages affichées
- **L’écran du bas de FFX-2** : jauges ATB en direct, compagnon dressphere avec file d’apprentissage, chaque Garment Grid dans sa forme réelle et un suivi d’histoire (étapes pour le chapitre 1 pour l’instant, nombres de scènes pour les autres)
- **Les mods qui remplacent des fichiers du jeu**, ajoutés depuis un zip ou lus depuis ton dossier de jeu, chacun avec son propre interrupteur. Une page pour les personnages PS2 de vyacharin renvoie vers les téléchargements de l’auteur ; l’application n’en contient pas. [Comment fonctionnent les mods](docs/mods.md)
- **Les dispositions de FFX** : Clean top, Enemy focus ou ton propre mélange
- **Un écran d’accueil** avec tes cartes de sauvegarde et des options pour la résolution, les textures, le volume et ce que montre l’écran du bas
- **Les succès** conservés dans l’application. Leur envoi à Steam est optionnel et désactivé par défaut.

**Final Fantasy X-2: Last Mission n’est pas inclus.** Il peut être ajouté si les utilisateurs le demandent ; contacte le responsable de ce fork si c’est ton cas.

La liste complète, avec ce qui a et n’a pas été vérifié, est dans [docs/changes.md](docs/changes.md).

## Appareil de test — Fairphone (Gen. 6), Android 16

Testé par le responsable du fork sur un **Fairphone (Gen. 6) sous Android 16**.

- **Processeur :** Qualcomm Snapdragon 7s Gen 3, GPU Adreno 810
- **CPU :** octa-cœur (1 × 2,5 GHz et 3 × 2,4 GHz Cortex-A720, 4 × 1,8 GHz Cortex-A520)
- **Mémoire :** 8 Go de RAM LPDDR5
- **Stockage :** 256 Go UFS 3.1, carte microSD jusqu’à 2 To
- **Écran :** 6,31 pouces LTPO AMOLED, 1116 × 2484 pixels, 120 Hz
- **Batterie :** 4415 mAh
- **Référence :** [spécifications techniques Fairphone](https://support.fairphone.com/hc/en-us/articles/38046290703122-Technical-specifications-for-The-Fairphone-Gen-6-and-Gen-6)

## Ce qui reste à tester

Les retours sur ces points sont les plus utiles :

- **FFX** : invocations, Overdrives, boss, blitzball, les longues vidéos et les succès
- **FFX-2** : dresspheres spéciaux, Creature Creator, chapitres 2 à 5 et la bonne fin
- **Tout appareil autre que l’AYN Thor.** Il faut un processeur ARM 64 bits, Android 11 ou plus récent et Vulkan 1.3.
- **Les fichiers GOG avec cette application.** La build sur l’appareil a été testée avec des fichiers Steam.
- **Les cartes SD et les lecteurs USB** avec **Play from here** : un joueur a commencé le jeu de cette façon pour l’instant
- **La carte et les coffres de FFX** dans la plupart des zones : seulement quelques-unes ont été vérifiées
- **Les mods**, surtout dans FFX-2, et **les appareils avec un seul écran**
- **Les longues sessions**

Problèmes connus :

- FFX-2 peut ralentir fortement pendant quelques minutes lorsque l’appareil surchauffe dans des lieux exigeants, comme le camp des Calm Lands.
- Succès envoyés à Steam : une version précoce a déverrouillé le mauvais succès. C’est corrigé, mais l’envoi réel n’est pas encore confirmé ; laisse **Send to Steam** désactivé si cela compte pour toi.

## Roadmap

La roadmap détaillée, lisible par les agents, est [docs/roadmap.md](docs/roadmap.md). Ses priorités actuelles sont :

1. **Android à écran unique et mise à l’échelle de l’affichage** : les modes `Fit`/`Stretch` sont implémentés ; la validation sur Thor reste nécessaire.
2. **Suivi d’histoire de FFX-2** : étapes écrites pour les chapitres 2 à 5 et conditions de chaque Episode Complete.
3. **Améliorations de l’application secondaire** : navigation à la manette, journalisation des performances, suivis, calculatrices et préréglages.
4. **Mesures de performance et de chaleur** avant toute offre d’un mode 60 fps optionnel.
5. **Travaux ultérieurs ou conditionnels** : téléchargement Steam, RetroAchievements et New Game+.

La liste originale d’idées reste dans [docs/ideas.md](docs/ideas.md). Les fonctionnalités ne sont pas promises tant que leur statut dans la roadmap ne les indique pas comme prêtes.

## Signaler un problème

Ouvre un [ticket sur Gitea](https://git.gregandev.fr/alfred/Final-Fantasy-X-X-2-HD-Remaster-Recomp/issues)
ou signale-le au responsable de ce fork, avec ton appareil, l’endroit dans le jeu et le journal.
Ne joins jamais de fichiers provenant du jeu ou de ta copie.

## Compiler toi-même

`tools/build_ondevice.sh` crée l’application pour les releases. Il faut le SDK Android et le NDK, un JDK, Python avec
capstone et pefile, ainsi que les paquets Termux listés dans `tools/pack_ondevice.py`. Les chemins suivent la configuration
d’origine de l’auteur ; il faudra probablement les adapter.

Fonctionnement : [la compilation sur l’appareil](docs/ondevice.md), [fichiers Steam et GOG](docs/releases.md),
[connexion Steam et succès](docs/steam.md).

## Réalisé avec

Ce projet a été écrit avec l’aide de Claude, le modèle d’IA d’Anthropic. Il s’appuie sur le travail
d’beaucoup d’autres personnes : voir [ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md). Le code est sous [licence MIT](LICENSE).

Ce projet n’est ni affilié ni approuvé par Square Enix ou Valve. Final Fantasy X/X-2 HD Remaster est © Square Enix.
