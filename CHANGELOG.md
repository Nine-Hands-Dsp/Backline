# Backline – historique des modifications

## 1.6.4 (28 déc. 2026)
- Sans NAS (chez un ami, par ex.), Backline fonctionne entièrement avec GitHub : liste toujours à jour, y compris les nouveaux VST3, versions, vignettes, changelogs et mises à jour de Backline.
- Plus de message rouge dans ce cas : la ligne d'état indique « GitHub (no NAS: notices unavailable) » et le bouton Notice est grisé. Dès que le NAS répond, les notices reviennent.

## 1.6.3 (25 déc. 2026)
- Onglet Session à jour (Session 1.2.0) : sous-projets inclus, fichiers audio déplacés retrouvés, contrôle de chaque fichier à l'import, plugins des autres marques absents de REAPER signalés, interface sans cadres.

## 1.6.2 (24 déc. 2026)
- Rubrique Updated : le nombre affiché est celui des mises à jour du jour (la liste garde tout l'historique).

## 1.6.1 (24 déc. 2026)
- Mise à jour automatique de Backline : la nouvelle version est cherchée aussi dans les Releases GitHub du dépôt Backline (plus seulement dans app/ du NAS) ; la plus récente des deux est téléchargée, installée, puis Backline se ferme et se relance.

## 1.6.0 (24 déc. 2026)
- Rubrique **Updated** à la place de Favorites (en haut) : liste chronologique des mises à jour des VST3 et des notices, la plus récente en premier, regroupées par jour, avec la date, l'heure et le passage de version (ex. v1.18.95 → v1.18.98). Si un même VST3 (ou une même notice) a été mis à jour plusieurs fois dans la journée, seule la dernière est gardée. Clic sur une ligne VST3 : son changelog ; sur une ligne notice : la notice.
- Historique des VST3 tiré des Releases GitHub (gardé d'une session à l'autre) ; historique des notices noté à chaque nouvelle notice vue sur le serveur.
- Favoris retirés (étoile et menu clic droit).
- Défilement à la molette beaucoup plus fluide : pas plus grand et animation douce synchronisée sur l'écran ; vignettes mises à l'échelle une seule fois au lieu d'à chaque image.
- Vignettes des VST3 refaites d'après les visuels actuels (ARC, Strong Pickle, MasterMix, Breath, Holyverb, Phase 90, Octopus, Ampire, Noize, etc.), plus Hush et S-Groove ; elles sont publiées sur GitHub (catalog/img) et Backline les met à jour toute seule, le NAS servant de secours.

## Catalogue (21 déc. 2026)
- Noize 1.0.0 (transposeur d'octave chaotique, famille Pitch & synthèse, type Guitar) ajouté à la liste intégrée, avec sa vignette.

## Catalogue (20 déc. 2026)
- Glued 1.0.0 (compresseur de bus, famille Filtre & dynamique, type Studio) ajouté à la liste intégrée, avec sa vignette ; pas encore de notice.

## 1.5.4 (18 déc. 2026)
- Bouton **Changelog** (et « Open the changelog » du clic droit) : télécharge le `CHANGELOG.md` du dépôt GitHub du VST3 (Nine-Hands-Dsp, branche par défaut), toujours la version du moment ; si GitHub ne répond pas ou que le dépôt n'en a pas, celui du NAS est utilisé.
- Bouton actif dès que le VST3 a un changelog sur le NAS ou une Release sur GitHub (avant : grisé sans changelog sur le NAS).
- VST3 Windows et macOS pris sur GitHub : version et téléchargement viennent maintenant toujours de la dernière Release GitHub qui contient le zip du système (Windows ou macOS), même si le NAS annonce un autre numéro ; le NAS ne sert plus que de secours (VST3 sans Release GitHub, ou GitHub injoignable). Le NAS garde la liste, les vignettes, les notices et la mise à jour de Backline lui-même.

## 1.5.3 (18 déc. 2026)
- Backline vérifie de nouveau sur GitHub les versions Windows et macOS des VST3.
- À chaque contrôle, Backline lit la liste du NAS (vignettes, notices, changelogs, versions) puis interroge les Releases GitHub de chaque VST3 (Nine-Hands-Dsp) : la version retenue est la plus récente des deux.
- GitHub : dernière Release qui contient le zip du système en cours (Windows ou macOS) ; si la version macOS n'est pas encore compilée, la Release précédente qui l'a est utilisée (3 dernières essayées). Sans l'API GitHub (pas de limite de 60 requêtes/h) : flux des Releases + vérification du zip.
- Téléchargement depuis GitHub quand GitHub est au moins aussi récent que le NAS, ou quand le NAS n'a pas le zip de ce système (macOS) ; sinon depuis le NAS.
- Dépôt et nom des zips d'après les adresses GitHub de la liste intégrée (ex. FM-9 → fm-9, FOG Z → FogZ-VST3-…).
- Ligne d'état : « Checked … – <NAS> + GitHub » ; message rouge si GitHub ne répond pas (versions du NAS seulement).
- NAS injoignable (chez un ami sans Tailscale, par ex.) : versions et téléchargements depuis GitHub seulement, avec un message dans la ligne d'état.
- Backline lui-même continue de se mettre à jour depuis le NAS.

## 1.5.2 (5 déc. 2026)
- Pages changelog : le texte « NINE HANDS | DSP · BACKLINE » est remplacé par le logo NineHands_Backline_v002.svg, un peu plus gros que le titre « <VST> — changelog ».
- Logo vectoriel blanc intégré aux ressources de l'appli, largeur = 1,6 × la largeur du titre (à 1,2 ×, les lettres paraissaient plus petites que le titre).

## 1.5.1 (30 nov. 2026)
- Numéro 1.5.1 (au lieu de 1.4.6) : le dépôt Backline.git du NAS contient une « Compilation v1.5.0 » du 22 nov. (code plus ancien, numéro augmenté par le Compilateur) ; une Backline installée en 1.5.0 ne proposerait pas une 1.4.x.
- Bouton **Changelog** à droite de **Notice** sur chaque carte (bleu plein comme Notice ; grisé tant que le VST n'a pas de changelog sur le NAS) ; aussi dans le menu clic droit (« Open the changelog »).
- Un clic télécharge `<Depot>/<Depot>-Changelog.md` depuis le serveur (NAS), le met en page (page sombre aux couleurs de Backline) et l'ouvre dans le navigateur ; copie gardée dans `%APPDATA%\NINE HANDS DSP\Backline\Changelogs`.
- Cartes élargies : 240 px minimum (au lieu de 136).
- Catalogue : nouveaux champs `changelog` et `changelog_maj`, remplis par Preparer-NAS et le Compilateur (« Publier sur le NAS ») à partir du CHANGELOG.md de chaque projet.

## 1.4.5 (état au 30 nov. 2026)
- CHANGELOG créé le 30 nov. 2026 ; à compléter à chaque demande de modification.
- Installe et met à jour les VST3 NINE HANDS | DSP depuis le NAS (wigastation, accès extérieur par Tailscale) au lieu de GitHub.
- Interface en anglais, logo NineHands_Backline_v002.svg, icône Backline__Icon_v001.svg ; filtres Guitar / Studio / Instrument ; installation de tout d'un coup ou un par un.
- Se met à jour toute seule (téléchargement, fermeture, réouverture) ; plus de lancement forcé en administrateur ; onglet Session ; téléchargement des notices dans un dossier choisi.
