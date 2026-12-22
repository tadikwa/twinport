<p align="center"><a href="README.md">English</a> · <b>Français</b></p>

<p align="center"><img src="assets/social-preview.png" alt="TwinPort : coop pour GTA VI sur VODKA" width="720"></p>

<h3 align="center">Jouez à GTA VI ensemble : sur un seul écran, ou avec un ami sur un autre PC.</h3>

<p align="center"><b>Un seul PC fait tourner le jeu.</b> Mod coop gratuit et open source pour GTA VI sur <a href="https://github.com/skuza-oss/vodka">VODKA</a> 0.9.0.</p>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-1.0.0-win64.zip"><img src="assets/download.svg" alt="Télécharger TwinPort 1.0.0 (Windows x64, 65,7 Mo)" width="400"></a>
  <a href="https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-Remote-Client-0.9.0-win64.zip"><img src="assets/download-remote.svg" alt="Télécharger le client Remote pour l'ami qui rejoint (Windows x64, 52,5 Mo, sans le jeu)" width="400"></a><br>
  <sub><a href="https://github.com/tadikwa/twinport/releases/tag/v1.0.0">1.0.0 : notes et SHA-256</a> · <a href="https://github.com/tadikwa/twinport/releases">Toutes les versions</a> · <a href="CHANGELOG.md">Historique (en anglais)</a></sub>
</p>

<p align="center"><a href="#jouer-à-distance-remote">Remote</a> · <a href="#modes">Modes</a> · <a href="#fonctionnalités">Fonctionnalités</a> · <a href="#installer">Installer</a> · <a href="#jouer">Jouer</a> · <a href="#limites-connues">Limites connues</a> · <a href="#feuille-de-route">Feuille de route</a> · <a href="#crédits-et-licences">Crédits</a></p>

> **TwinPort 1.0.0 est la première version stable. Elle fonctionne uniquement avec VODKA 0.9.0** : mettez d'abord VODKA à jour, la 0.8.1 et les versions plus anciennes sont refusées. Remote et l'écran partagé gauche/droite restent expérimentaux, et certains points ne sont pas encore vérifiés : tout est dans les [limites connues](#limites-connues).

## TwinPort 1.0 en bref

- **Quatre façons de jouer** : Solo, caméra partagée jusqu'à quatre, écran partagé à deux, ou [Remote](#jouer-à-distance-remote) avec un ami sur un autre PC.
- **Jeu direct** : dans **Options**, choisissez **Jouer lance directement le jeu**, sans la fenêtre du lanceur VODKA, ou **Jouer ouvre le lanceur VODKA** comme avant.
- **Mode TV** : `TwinPort.exe --tv` ouvre un menu plein écran pour le canapé, dans le style rétro de TwinPort, entièrement à la manette.
- **Steam et Big Picture** : ajoutez `TwinPort.exe` à Steam avec `--play` ou `--tv`. Steam suit la partie, et TwinPort se ferme avec elle. [Comment faire](#steam-et-tv).
- **Mises à jour depuis GitHub** : TwinPort affiche une nouvelle version en bas à gauche et l'installe sur place. Réglages, sauvegardes et mods sont conservés, chaque fichier est vérifié, et **Outils** remet la version précédente.
- **Plus de manettes dans le lanceur** : Switch Pro, 8BitDo et les autres manettes lues par le SDL de VODKA apparaissent sous leur vrai nom ; on les essaie et on les attribue dans **Outils > Manettes de jeu**. La manette virtuelle de Steam Input n'est plus comptée en plus de la vraie.
- **DLSS, FSR et XeSS en coopération**, avec un historique d'image par joueur en écran partagé. FSR et XeSS n'ont été essayés que sur une carte NVIDIA : les retours sur AMD et Intel sont bienvenus.
- **Un écran partagé plus rapide** : TwinPort ne dessine que la partie visible de chaque vue. Sur le PC de test (4K, ray tracing, DLSS Qualité), environ 10 % d'images par seconde en plus en haut/bas et 13 % en gauche/droite que sans ce travail.

**Nouveau depuis la 1.0.0 RC 2**

- **VODKA 0.9.0** : le jeu en coopération est construit sur la nouvelle VODKA. Sa régularité d'images (Smooth frame pacing) et son image Ray Reconstruction maintenue sont laissées de côté quand deux vues sont dessinées, car elles sont faites pour une seule vue.
- **Joueurs plus stables** : la caméra partagée ne tourne plus toute seule, la vue du joueur 2 garde sa direction après avoir été à terre, et un joueur qui pousse le stick sans avancer retrouve une marche normale au bout d'une seconde environ.
- **Un premier Jouer qui marche** : quand VODKA le refuse parce qu'il vérifie le pilote NVIDIA, TwinPort attend et le relance tout seul.

<p align="center"><img src="assets/screenshots/tv-mode.png" alt="Mode TV de TwinPort : un grand bouton Jouer, le mode, les mods externes et le lancement, pensé pour la manette" width="640"></p>

Tout le détail, corrections comprises : [historique (en anglais)](CHANGELOG.md).

## Jouer à distance (Remote)

**Un seul jeu, deux PC.** Vous lancez GTA VI. Votre ami rejoint la partie en joueur 2 depuis son PC, avec **sa propre vue en plein écran, le son du jeu et sa propre manette**, vibrations comprises. Il n'a besoin ni de GTA VI, ni de VODKA, ni de TwinPort : seulement du petit [client Remote](https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-Remote-Client-0.9.0-win64.zip), sans rien installer.

| Sur votre PC : choisissez Remote, copiez l'invitation | Sur le PC de votre ami : la partie apparaît toute seule |
|--|--|
| <img src="assets/screenshots/remote-options.png" alt="Menu Options de TwinPort : mode Remote coché et commande pour copier l'invitation" width="420"> | <img src="assets/screenshots/remote-client-home.png" alt="Client Remote, page d'accueil : une partie est trouvée sur le réseau" width="420"> |

| | Vous (l'hôte) | Votre ami |
|--|--|--|
| 1 | Dans TwinPort : **Options > Coop - Remote (expérimental)**, **Jouer**, puis **Jouer** dans VODKA | Extraire le ZIP du client Remote, ouvrir `TwinPortClient.exe`, brancher une manette Xbox |
| 2 | Quand TwinPort affiche `TwinPort Remote prêt` : **Options > Copier l'invitation Remote**, puis l'envoyer en privé (valable 3 minutes, la première fois seulement) | Cliquer sur **Rejoindre**, coller l'invitation, puis le grand bouton **Rejoindre** |
| 3 | Charger la partie | Appuyer sur **START** |

> **Remote est expérimental.** Les deux PC doivent être sur le **même réseau local** : pas encore par Internet ni par VPN. Un seul joueur distant, image en 1280x720. Nous l'avons essayé avec l'hôte et le client sur un même PC, **pas encore entre deux PC**.

**[Guide complet de Remote, en anglais : matériel, captures de chaque étape, dépannage et sécurité](docs/REMOTE.md)**

## Modes

| | Solo | Caméra partagée | Écran partagé | Remote (expérimental) |
|--|--|--|--|--|
| Joueurs | 1 | Jusqu'à 4 | 2 | 2 |
| Où | Un PC | Un PC, un écran | Un PC, un écran | Deux PC sur le même réseau local |
| Image | VODKA d'origine, sans le mod coop | Une caméra qui suit le groupe | Chacun a sa caméra et son affichage : haut/bas, ou gauche/droite (expérimental) | Le joueur 2 a sa propre vue en plein écran sur son PC |
| Il faut à chaque joueur en plus | - | Une manette | Une manette | Une manette Xbox et le client Remote |
| Vitesse sur le PC de test* | Environ 42 images par seconde | Environ 38 | Environ 14 à 17 par joueur | Deux vues sont dessinées : comptez la vitesse de l'écran partagé |

<sub>* RTX 5070 Ti, 4K, DLSS Qualité, ray tracing, forte pluie : une scène lourde. Jusqu'à 21 environ par joueur dans des scènes plus légères. Une résolution plus basse ou le ray tracing coupé vont plus vite.</sub>

<p align="center"><img src="assets/screenshots/launcher.png" alt="Fenêtre principale de TwinPort avec ses modes" width="676"></p>

## Fonctionnalités

- **Rejoindre à tout moment** : les joueurs 2 à 4 appuient sur START, sans mettre le jeu en pause. Le joueur 2 peut partir et revenir.
- **Son personnage** : le joueur 2 peut jouer Jason ou Lucia quand l'histoire les rend disponibles.
- **Ses armes** : munitions réelles pour les joueurs 2 à 4, ou illimitées, et une roue des armes pour le joueur 2 en écran partagé.
- **Une visée à sa main** : automatique, assistée ou libre pour les joueurs 2 à 4.
- **Entraide** : santé, joueur à terre et réanimation, regroupement de l'équipe en un bouton, tir ami coupé par défaut.
- **Véhicules** : roulez ensemble, au volant ou en passager. Celui qui conduit peut viser et tirer, tourner la caméra partagée avec son propre stick, et sentir la voiture dans sa manette. En écran partagé, la vue du joueur 2 prend du recul en véhicule et tourne avec lui.
- **Caméras** pour l'écran commun : classique, intelligente ou aérienne.
- **Gestion des manettes** : voir chaque manette en direct, l'attribuer à un joueur, tester les vibrations. Xbox, DualShock 4 et DualSense.
- **Huit langues** : anglais, français, espagnol, allemand, italien, portugais du Brésil, russe et chinois simplifié (TwinPort et son menu en jeu).
- **Votre jeu reste le vôtre** : sauvegardes, réglages et mods ne sont pas touchés. Le Solo est à un clic.

<p align="center"><img src="assets/screenshots/controllers.png" alt="Gestion des manettes de TwinPort, avec quatre places de joueur" width="600"></p>

## Installer

Il faut GTA VI qui tourne sur **VODKA 0.9.0**, Windows 10 ou 11 (64 bits) et une manette par joueur.

1. Téléchargez [TwinPort](https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-1.0.0-win64.zip) et extrayez son dossier `TwinPort` à côté de `vodka.exe`.
2. Ouvrez `TwinPort\TwinPort.exe` et choisissez un mode. Remote est dans **Options**.
3. Cliquez sur **Jouer**, puis sur **Jouer** dans VODKA. Avec **Options > Jouer lance directement le jeu**, le jeu démarre sans la fenêtre de VODKA.

TwinPort n'est pas signé : si SmartScreen s'affiche, cliquez sur **Informations complémentaires**, puis **Exécuter quand même**.

**Mettre à jour :** à partir de la 1.0, TwinPort propose lui-même chaque nouvelle version (en bas à gauche, ou **Outils**), uniquement depuis sa release GitHub. Passez d'abord VODKA en 0.9.0 (les versions plus anciennes sont refusées). Depuis la 1.0.0 RC 1 (son gestionnaire de mises à jour a des défauts connus), la 0.9.2 ou une version plus ancienne (sans gestionnaire), à la main une fois : fermez TwinPort et VODKA, puis extrayez le nouveau dossier `TwinPort` par-dessus l'ancien. Recochez **Charger les mods externes** si vous l'utilisiez. Pour couper la vérification quotidienne, écrivez `off` dans `TwinPort\update-check.txt`.

### Steam et TV

Dans Steam : **Jeux > Ajouter un jeu non-Steam à ma bibliothèque**, choisissez `TwinPort\TwinPort.exe`, puis dans ses **Propriétés**, sous **Options de lancement**, écrivez :

- `--play` pour lancer directement le jeu avec vos derniers réglages TwinPort : Steam affiche le jeu en cours jusqu'à sa fermeture ;
- `--tv` pour le menu TV de TwinPort, pensé pour Big Picture et la manette. Il revient après la partie.

**Revenir au jeu d'origine :** choisissez **Solo**, puis **Jouer**. **Désinstaller :** Outils > Rétablir le Solo et désinstaller.

## Jouer

1. **Tester & régler** donne un joueur à chaque manette, avec **A**.
2. Une fois le jeu à l'écran, les joueurs 2 à 4 appuient sur **START** sur leur manette. En écran partagé, l'écran se coupe à ce moment.
3. **F8** ou **RB + flèche droite** ouvre le menu TwinPort : joueurs, réanimation, regroupement, caméra et disposition de l'écran, règles de coop, langue.

| Joueurs 2 à 4 (noms Xbox) | |
|--|--|
| Stick gauche | Se déplacer, diriger |
| A (maintenu) | Courir |
| Y | Monter dans un véhicule ou en descendre |
| LT, stick droit | Viser |
| RT | Attaquer, ou accélérer |
| LB | Changer d'arme ; maintenu, roue du joueur 2 (écran partagé, à pied) |
| **Au volant** | RT accélère, LT freine |
| LB (maintenu) + stick droit, RB | Viser et tirer en conduisant ; X change d'arme |
| RB seul | Frein à main |
| Stick droit, R3 | Tourner la caméra partagée, regarder derrière (caméras intelligente et aérienne) |
| B | Ramasser un objet, se dégager |
| X | Sauter (petits bonds pour l'instant) |

Un problème ? Outils > **Messages et erreurs**, **Ouvrir le journal TwinPort** et **Diagnostic des manettes** se copient dans un [rapport de bug](https://github.com/tadikwa/twinport/issues). Relisez-les avant : un journal peut contenir le nom de votre PC.

## Limites connues

- **VODKA 0.9.0 uniquement**, avec la version du jeu qu'elle fait tourner. VODKA 0.8.1 et les versions plus anciennes sont refusées ; une VODKA plus récente demande un nouveau TwinPort.
- **Mises à jour** : n'utilisez pas le gestionnaire de mises à jour intégré **de la 1.0.0 RC 1** : si un fichier est verrouillé ou si la mise à jour est coupée, la sauvegarde de la version précédente ou un fichier que vous avez modifié peut être perdu. Installez cette version à la main ; le gestionnaire de la RC 2 et des suivantes est corrigé et essayé par script, mais son bouton n'a pas encore servi à une vraie mise à jour.
- **Mode TV** : le menu n'écoute les manettes que lorsqu'il est au premier plan. S'il ne réagit pas, mettez-le une fois au premier plan (Alt+Tab ou un clic). `--tv` envoyé à une fenêtre TwinPort classique déjà ouverte met seulement cette fenêtre au premier plan.
- **Remote** : expérimental, même réseau local seulement, un seul joueur distant. [Détails (en anglais)](docs/REMOTE.md#current-limits).
- **Vitesse** : l'écran partagé et Remote dessinent le monde deux fois. Voir le tableau plus haut. Dans un lieu nouveau, le jeu peut se figer environ une seconde, le temps que VODKA 0.9.0 prépare ses shaders ; cela ne revient pas la fois suivante.
- **Mémoire vidéo** : environ 11,5 Go pour le jeu en écran partagé sur le PC de test, dans la même scène, plus ce que prend Windows.
- **Son en écran partagé** : la gauche et la droite suivent la caméra du joueur 2, donc le joueur 1 peut entendre un son du mauvais côté. Le client Remote joue le même son que l'hôte.
- **Image** : les nuits sont plus sombres qu'avec VODKA 0.8.1, surtout dans les ombres ; VODKA seule montre la même chose. En Solo et en caméra partagée, son Smooth frame pacing affiche moins d'images, mais régulières ; il se coupe dans les réglages de VODKA (F10).
- **Image en écran partagé** : le décor peut encore scintiller un peu, et des passants proches peuvent passer en version simplifiée. Certaines indications du jeu s'affichent dans la moitié du joueur 2. La génération d'images (Frame Generation) est coupée tant que l'écran est partagé ; en caméra partagée, elle marche avec FSR et XeSS, pas avec DLSS en coopération. En haut/bas sur un écran plus large que 16:9, les étiquettes des autres joueurs peuvent être un peu décalées.
- **Démarrage** : VODKA s'arrête parfois quelques secondes après Jouer avec `0x80000003`, en Solo aussi. Cliquez de nouveau sur **Jouer**. Juste après l'ouverture de sa fenêtre, VODKA peut répondre que l'installation est déjà utilisée, le temps de vérifier les réglages du pilote NVIDIA : TwinPort attend la fin de cette vérification et relance **Jouer** tout seul, une seule fois.
- **Rain Fix de VODKA 0.9.0** : cette option de VODKA, active par défaut, reprend votre partie sur une vue fixe. Le joueur 1 touche un stick pour prendre la main ; les autres joueurs appuient ensuite sur START.
- **Manettes** : les Switch Pro et 8BitDo passent par SDL seulement si le jeu est lancé par le bouton Jouer de TwinPort, et n'ont été essayées qu'avec des manettes virtuelles. Les anciennes manettes DirectInput ne marchent pas encore en Coop. Une manette branchée pendant la partie apparaît dans TwinPort après la partie. La DualShock 4 n'a été essayée qu'avec des manettes virtuelles ; la DualSense n'a pas été essayée. Remote demande une manette Xbox (XInput).
- **Caméra partagée** : quand le joueur 1 vise, la vue ne suit que lui.
- **Joueurs 2 à 4** : leur saut ne décolle pas vraiment du sol, et ils n'apparaissent pas sur la carte.
- **Signalés, jamais reproduits sur le PC de test** : la caméra du joueur 2 qui tourne seule en écran partagé, et le déplacement après avoir rejoint la partie dans un bâtiment. Si vous les voyez, `shvi.log` et une courte vidéo aident beaucoup.
- **Autres mods** : Kérosène (**Charger les mods externes**) n'est pas encore vérifié sur VODKA 0.9.0. Laissez Frame Warp de VODKA coupé. Parsec n'est pas essayé.

<details><summary><b>Ce qui a été essayé, et comment</b></summary>

« Automatique » : de vraies parties, pilotées par des manettes Xbox virtuelles sur un seul PC.

| | |
|--|--|
| 1.0.0 depuis son ZIP publié, sur VODKA 0.9.0 : premier démarrage, écran partagé (les deux dispositions), quatre joueurs, caméra partagée, Solo, conduite, jeu direct, mode TV, Remote sur un même PC | Automatique |
| Vitesse de l'écran partagé sur VODKA 0.9.0 | Automatique, sur les mêmes fichiers de jeu que la 1.0.0 : 1 à 4 % de moins que la RC 2, à l'arrêt et en marchant, avec et sans ray tracing, en DLSS Quality et Performance ; FSR et XeSS se chargent et gardent la même vitesse. Carte NVIDIA seulement |
| Lanceur 1.0 : jeu direct, mode TV, Steam Big Picture avec `--play` et `--tv` | Automatique, avec une manette virtuelle |
| Mises à jour | Tests hors jeu (téléchargements faussés, chemins dangereux, coupure simulée à chaque étape, nettoyage en échec, retour arrière) et le passage du ZIP publié de la RC 2 à la 1.0.0, puis retour, fichiers du joueur conservés. Un vrai téléchargement depuis GitHub a été essayé par script, de la RC 1 à la RC 2. **Le bouton de mise à jour lui-même n'a pas été essayé** |
| FSR et XeSS en coopération, RC 2 | Automatique, en jeu : écran partagé et caméra partagée, avec et sans génération d'images, carte NVIDIA seulement. **Pas essayé sur AMD ou Intel** |
| Vitesse de l'écran partagé, RC 2 | Automatique : la même partie, le changement activé puis coupé toutes les 10 secondes, à l'arrêt et en marchant, carte NVIDIA seulement |
| Manettes physiques | Jouées par l'auteur sur la 0.7.0, la 0.8.0 Alpha 1 et le candidat Beta 3 ; aucun essai noté sur la 0.9.2 ni la 1.0 |
| Remote | Automatique, hôte et client sur un même PC ; pas entre deux PC |
| Munitions réelles | Automatique, quatre armes du joueur 2 : 146 tirs, 146 balles ; pas toutes les armes |
| Roue du joueur 2, départ et retour, Jason et Lucia, véhicules | Automatique |
| Règles de coop, tir ami, joueur à terre et réanimation, modes de visée | Automatique ; pas encore en mission |
| Gauche/droite, deux vues 16:9 entières sur un écran 32:9 (5120x1440, Ultrawide de VODKA activé ou non) et en 7680x2160 | Automatique sur un vrai écran 5120x1440 ; 7680x2160 rendu sur cet écran, sans écran 7680x2160 |
| Issue 1 : joueurs 2 à 4 qui montent et descendent de voiture | Automatique : 60 fois de suite par partie, caméra partagée et écran partagé, aucun blocage (la 0.9.0 se bloquait en quelques fois) |
| Kérosène | Automatique, sur VODKA 0.7.6 seulement |

</details>

## Feuille de route

TwinPort suit VODKA par petites versions régulières. La suite, sans date ni promesse :

1. **Remote vérifié entre deux PC**, puis **par Internet**, sans VPN ni réglage du routeur. Nous étudions [Tailcat](https://github.com/tailscale/tailcat) pour cela.
2. **Le bouton de mise à jour vérifié** sur de vraies mises à jour, maintenant qu'une version plus récente existe.
3. **Un mode TV plus simple** : toujours au premier plan et prêt pour la manette, quelle que soit la façon de le lancer.
4. **Un écran partagé encore plus rapide** : avec le ray tracing, le jeu reconstruit une partie de ses données à chaque changement de vue.
5. **Un son gauche/droite juste** pour chaque joueur en écran partagé.
6. **Plus de matériel réel** : cartes AMD et Intel, manettes Switch Pro, 8BitDo et DualSense. C'est là que vos retours aident le plus.

Idées et rapports de bug sont les bienvenus dans les [issues](https://github.com/tadikwa/twinport/issues).

## Crédits et licences

TwinPort repose sur le travail d'autres personnes. Merci à :

- [VODKA](https://github.com/skuza-oss/vodka) par skuza et ses contributeurs, qui fait tourner le jeu ;
- [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) par **vyksav**, la base du plugin coop, et son [portage VODKA](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) par **ToxiCreep** ;
- **ScriptHook VI** par ses contributeurs, et sa NativeDB (CC BY 4.0, incluse sans modification). Son dépôt est hors ligne aujourd'hui ; ses sources sont dans notre archive des sources.

Liste complète : [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Lanceur : MIT. Plugin coop, patches et scripts : GPL-3.0-or-later. Chaque version est publiée avec ses sources complètes. [Comment ça marche](docs/HOW-IT-WORKS.md) · [Compiler](docs/BUILD.md) (en anglais)

TwinPort est un mod indépendant, gratuit et non commercial. Il n'est pas fait par les auteurs de VODKA, et n'est ni affilié à Rockstar Games ou Take-Two Interactive, ni approuvé par eux. Il ne contient aucun fichier du jeu.

<p align="center"><sub>A little experiment by Tadikwa.</sub></p>
