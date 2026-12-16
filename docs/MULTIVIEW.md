# Split-screen local : moteur multivue

Branche expérimentale `feature/independent-streaming`. Rien de ce document n'est publié.
Étiquettes utilisées : **[hypothèse]**, **[prototype]**, **[compilé]**, **[test unitaire]**,
**[intégration]**, **[essai en jeu]**, **[confirmé]**.

Objectif de TwinPort 0.4.0 (décision du 2026-12-14) : **le split-screen local, et lui seul**.
Deux joueurs, deux manettes, deux caméras indépendantes, dans une seule fenêtre de jeu.
L'image est composée sur la carte graphique, sans passer par le CPU ni par la mémoire partagée.
Priorités : fluidité, stabilité, puis qualité d'image. Deux vues jouables en résolution réduite valent mieux
que deux vues 4K injouables. Le LAN streaming et la visionneuse externe sont reportés (§8).

## 1. Modes

| Mode | Joueurs | Caméras | Écrans | État |
|---|---|---|---|---|
| Shared Camera (actuel) | 2 | 1 partagée (caméra dynamique) | 1 | livré en 0.3.0, [confirmé], inchangé |
| Horizontal Split (haut/bas) | 2 | 2 indépendantes | 1 | [essai en jeu] jouable, image à stabiliser |
| Vertical Split (gauche/droite) | 2 | 2 indépendantes | 1 | [compilé] ; vraies vues 16:9 sur 32:9 : [essai en jeu] (§6 sexies) |
| Visionneuse externe (premier prototype) | 2 | 2 | 2 fenêtres | outil de diagnostic, **pas un objectif** |
| LAN streaming | 2 | 2 | 2 machines | reporté après le split-screen |

```
plugin (story_probe.asi)        pont caméra (shvi_core.dll)          runner (vodka-coop.exe)
pose caméra de chaque joueur ─▶ un tick sur N rend la      ─▶ étiquette suivie jusqu'à ─▶ present
  SecondView::update             caméra de P2 (période)        present (coopview.rs)        ├ split : moitié de la vue
  + disposition choisie ─────────────────────────────────────▶ vodka_coop_split_layout     │  dans l'image composée (GPU)
                                                                                            └ visionneuse (diagnostic)
```

Shared Camera et Solo : sans `twinport-second-view.cfg`, le pont n'appelle jamais `vodka_coop_tick_view`,
`coopview` reste inactif, et `present` suit exactement l'ancien chemin. Le mode Solo utilise le `vodka.exe`
d'origine, il n'est pas concerné. Quand P2 cesse d'être rendu (clone retiré, menu), la fenêtre redevient entière
après 30 images.

## 2. Ce que l'étude du moteur a montré

- Le titre décide seul de ce qu'il dessine. VODKA traduit ses commandes D3D12 et ne connaît pas de « scène » à re-rendre.
  Les seuls points d'entrée sur la caméra sont ceux du pont : BuildFrame `0xA81940`, PrepareScene `0x11C68F0`,
  BuildFrustum `0x11C6CA0`, ApplyView `0x874E80`. La caméra de jeu passe par PublishSceneCamera `0xF51CB0`
  et UpdatePlayerControlCam `0xA81FA0`, qui orientent la marche de P1 : elles ne sont pas touchées.
- **Deux vues dans une même frame : jugé irréaliste.** Il faudrait rejouer tout le rendu d'une frame
  (visibilité, ombres, lumières, post-traitement, cibles intermédiaires) avec une autre caméra, dans un moteur fermé
  prévu pour une seule vue.
- **Multiplexage temporel : retenu.** Une frame sur N est un rendu complet avec la caméra de P2.
  Il y a toujours un seul monde et une seule simulation.

## 3. Premier essai (2026-12-14, visionneuse externe) : pourquoi l'image sautait

Retour de l'utilisateur : les deux personnages sont présents et la seconde fenêtre affiche le jeu, mais
l'ensemble est **injouable**. L'image saute environ chaque seconde. Prototype **non validé**.
Journaux : `_work/test-071/streaming-test-logs/20261214-090618/` du dépôt de développement.

Mesures (`launcher.log`) :

| | Avant l'arrivée de P2 | Avec P2 (période 3) |
|---|---|---|
| Images par seconde, total | 34 à 40 | 13 à 15 |
| Attente du GPU par l'hôte | 0,0 ms | ~14 ms par image |
| Saccades (`hitch`) | rares | environ une image sur deux, ~92 ms |

Causes, de la plus lourde à la plus légère :

1. **Lecture GPU→CPU synchrone** (`read_view`, marquée `shortcut:`). À chaque image de P2, l'hôte attendait la fin de
   toute la file GPU, puis copiait ~33 Mo (4K) vers la mémoire partagée. Cela casse le travail en parallèle du CPU
   et du GPU : `gpu_wait` ≈ 27 ms sur les saccades. **[confirmé par les journaux]**
2. **NVIDIA Reflex** voit ce retard et endort la simulation avant le tick suivant : `reflex_ms` ≈ 58 ms
   sur les saccades. C'est la plus grosse part de chaque à-coup. **[confirmé par les journaux]**
3. **Cadence inégale de la période 3** : P1 recevait deux images puis un trou (A A _), soit une saccade intégrée
   même sans aucun coût. La période 2 donne une alternance régulière. **[déduit]**
4. **Historique DLSS mélangé** (§5) : un seul historique pour deux caméras, donc des fantômes de l'autre vue.
   **[hypothèse forte]**, non mesurable dans les journaux.
5. Visionneuse : copie et conversion CPU, cadence propre, sans synchronisation avec l'écran. **[déduit]**

Compteurs d'étiquetage : 512 images P2, 1026 images P1, aucune image perdue ni hors ordre (`not_begun=0`,
`not_run=0`). Si le routage était décalé d'une image, P1 aurait vu la caméra de P2 dans sa fenêtre, une image sur trois.
**Non vérifié** par capture. En split-screen, ce défaut serait visible immédiatement : les deux moitiés
s'échangeraient leur contenu.

## 4. Split-screen composé sur le GPU [compilé]

Ce qui est réutilisé du prototype : le plugin (caméra orbitale de P2 sur son stick droit, routage de sa manette),
le pont caméra (ordonnanceur, période), l'étiquetage des frames dans le runner. Seule change la sortie.

À chaque `present` (`host.rs`, sur la liste de copie déjà envoyée en avance, **sans attente**) :

1. La bande centrale de l'image qui vient d'être rendue est copiée dans la moitié de son joueur d'une image
   composée, qui reste sur la carte (`coopview::record_split`, une `CopyTextureRegion`).
2. L'image composée est copiée dans l'image affichée, puis le HUD et les menus du titre sont posés par-dessus,
   comme avant.

L'autre moitié garde la dernière image de l'autre vue. Avec la période 2, chaque moitié est rafraîchie une image sur deux,
de façon régulière. Coût : deux copies GPU→GPU par image (une demi-image puis une image entière, environ 0,1 ms à 4K).
Il n'y a ni lecture CPU, ni mémoire partagée, ni attente.

Dispositions (`coopview::split_region`, testées) :

| Disposition | Moitié de P1 | Moitié de P2 | Ce qui est montré de chaque rendu 16:9 |
|---|---|---|---|
| **Horizontale** `top-bottom` (défaut) | haut | bas | bande centrale pleine largeur, moitié de la hauteur : même champ horizontal que le jeu, image très large |
| **Verticale** `side-by-side` | gauche | droite | bande centrale pleine hauteur, moitié de la largeur : champ horizontal réduit de moitié, effet « zoom » |

Le recadrage garde les proportions : aucune image n'est écrasée. Il jette en revanche la moitié des pixels rendus
(voir §6). La suite serait de rendre directement au bon rapport via BuildFrustum. **[hypothèse]** : ce hook permet
de régler le rapport d'aspect et le champ de vision.

Réglage : fichier `twinport-second-view.cfg` à la racine du paquet, par exemple `2 top-bottom` ou `2 side-by-side`.
Le premier mot est la période, à garder à 2 pour le split-screen. Ajouter `keep-history` pour l'essai DLSS du §5.
`viewer` rétablit la visionneuse externe (diagnostic).

## 5. Historiques temporels (DLSS, TAA, exposition)

VODKA remplace l'upscaler FidelityFX du titre par DLSS (`crates/larp-gpu/src/dlss.rs`). Le titre fournit à chaque image
la couleur, la profondeur, les vecteurs de mouvement, le jitter et un drapeau de reset. Constats :

- **Avant** : une seule « feature » DLSS pour les deux vues. Pendant le premier essai, chaque image de P1 était accumulée
  par-dessus l'historique d'une image de P2, et inversement : fantômes et traînées de l'autre caméra. **[hypothèse forte]**
- **Vecteurs de mouvement** : le titre les calcule par rapport à la caméra de l'image précédente, qui est celle de l'autre
  joueur. **[hypothèse]** (aucune matrice ne passe par DLSS, on ne peut pas les corriger à ce niveau.)
  Même avec un historique séparé, la reprojection serait fausse.
- **Maintenant** [compilé] :
  - une feature DLSS **par vue**, choisie selon la vue de l'image que le thread de rendu prépare
    (`coopview::rendering`), avec un compteur d'images par vue ;
  - par défaut, **l'historique repart de zéro à chaque image** tant que les vues alternent (`coopview::history_reset`).
    C'est stable : pas de fantôme ni de traînée. En contrepartie, l'image est un peu plus crénelée, car DLSS
    n'accumule plus d'une image à l'autre. Choix conforme à la priorité « stabilité » ;
  - `keep-history` garde un historique par vue, pour comparer. **[hypothèse]** : traînées en mouvement de caméra,
    à cause des vecteurs ci-dessus ;
  - avec une période impaire, une vue verrait deux images de suite : garder la période 2.
- **Exposition automatique** : elle est calculée par DLSS dans la feature, donc par vue maintenant. Avec un reset
  à chaque image, **[hypothèse]** l'exposition pourrait varier d'une image à l'autre. À observer.
- **Ray Reconstruction** : non utilisée dans la configuration testée. Elle garde un seul historique (`shortcut:` dans `dlss.rs`).
- **TAA propre au titre, occlusion GPU, streaming du monde** : non touchés (§7).
- **Caméra précédente du titre, localisée** (désassemblage de ApplyView, RVA `0x874E80`) : l'objet propriétaire du
  viewport principal garde la caméra de l'image précédente : pose de 64 octets à `+0x830`, objectif (FOV, plans) à
  `+0x880`, bit `0x08` de l'octet `+0x8A0` = « précédente valide ». ApplyView en dérive la reprojection (appel à
  `0x140875BC0` avec `prev = owner+0x830`). En alternance, cette caméra précédente était **toujours celle de l'autre
  joueur** : vecteurs de mouvement énormes, donc flou de mouvement du titre très fort et entrée DLSS instable. C'est
  ce que montre la vidéo du deuxième essai (§6 bis).
- **Correction** [compilé, non testé en jeu] dans `plugin/coop_camera_bridge.inl` : le pont garde une « dernière caméra »
  par vue (P1, P2). Avant chaque ApplyView, il remet dans l'objet celle de la vue en cours (ou efface le bit `0x08`,
  ce qui donne une coupure de caméra propre au titre), puis la sauve après l'appel. Trois signatures du titre sont
  vérifiées au démarrage ; sinon le pont se désactive et l'écrit dans `shvi.log`. Avec des vecteurs justes,
  `keep-history` (historique DLSS par vue) redevient une option à essayer, **[hypothèse]**.

## 6. Cadence et performance

Le multiplexage partage un seul budget : **FPS par joueur = FPS total ÷ 2** (période 2). Le titre plafonne à 60 images par seconde
(`frame_rate=60`). Le maximum théorique est donc de **30 FPS par joueur**.

Avant l'arrivée de P2, à 3840x2160 (DLSS Qualité), le total était de 34 à 40 FPS, soit environ **17 à 20 FPS par joueur**
attendus en split-screen à cette résolution. Pour approcher 30 FPS par joueur, il faut environ 60 FPS au total.

- Si le jeu est limité par le **GPU**, baisser la résolution (2560x1440, voire 1920x1080) ou le mode DLSS (Performance)
  fera monter le total. Le recadrage du §4 jette la moitié des pixels : une définition réduite se voit moins.
- S'il est limité par le **CPU** (traduction des commandes, thread de rendu du titre), la résolution n'y changera rien.
  30 FPS par joueur serait alors hors de portée du multiplexage temporel.
- **À mesurer** au prochain essai. Le runner écrit toutes les 5 secondes une ligne
  `TwinPort views: each player's frames` (FPS, moyenne, p99, 1 % low pour chaque joueur).
  On compare 1440p et 4K : si le total monte nettement en 1440p, la limite est le GPU.

### 6 bis. Deuxième essai (2026-12-14, split-screen composé, 2560x1440) : mesures

- **Routage et composition : corrects.** 2048 images de P2 et 2047 de P1, aucune image perdue, rejouée ou
  non publiée. Vidéo analysée image par image : P1 toujours en haut, P2 toujours en bas, aucun échange, aucun éclair
  d'une seule image, aucun écrasement d'une moitié par l'autre. Pas de lecture GPU→CPU (0,0 Mo) ni d'attente.
- **Instabilité visible** : flou de mouvement directionnel fort dans les deux vues, même personnage immobile. Cause :
  caméra précédente partagée (§5), corrigée depuis [compilé].
- **Cadence** : environ 20 FPS par joueur (moyenne 47 à 52 ms, p99 52 à 58 ms, 1 % low 16 à 19 FPS), puis 14 à 15 FPS
  sur les 40 dernières secondes (p99 jusqu'à 115 ms), alors que la mémoire vidéo et les pools géométrie/ray tracing
  montaient : chargement du monde. Total 38 à 42 FPS. Conclusion corrigée au §6 ter : la limite (CPU ou coûts GPU
  indépendants de la résolution) **n'est pas encore identifiée**.
- Étiquettes P1/P2 du HUD qui clignotent dans la moitié haute : mineur, non corrigé.

### 6 ter. Troisième essai (2026-12-14, après la correction de la caméra précédente)

Journaux : `_work/test-071/streaming-test-logs/20261214-split-0947/` ; vidéo de l'utilisateur (41 s).

- **Correction active** : `shvi.log`, 09:47:40, « last camera kept per view » (`shvi_core.dll` `4A3C…BAE1`).
  Routage toujours exact (2048 images par joueur, 0 perdue, 0 rejouée).
- **Netteté** : caméra immobile, image nette, nette amélioration. Caméra en rotation : flou de mouvement directionnel
  qui reste. Il couvre désormais l'intervalle réel entre deux images de la même vue, soit 2 ticks (~45 ms), donc
  deux fois plus long qu'en solo. C'est la conséquence logique de vecteurs justes, pas une erreur [déduction].
  Piste : flou de mouvement coupé ou réduit dans le menu F10 de VODKA.
- **La composition n'ajoute aucun flou** : la bande est copiée pixel pour pixel (`CopyTextureRegion`, sans mise
  à l'échelle) depuis la sortie DLSS 2560x1440.
- **Cadence** : 20 à 23 FPS par joueur (moyenne 44 à 50 ms, p99 46 à 58 ms, meilleur passage 22,3 à 23,1 FPS
  avec p99 ~47 ms). Plus de dégradation en fin de session. Total 40 à 45 FPS. Deux à-coups de 1,15 s et 0,19 s
  = création de pipelines (`pso_wait` 1126 ms et 167 ms) : la caméra de P2 fait découvrir de nouveaux matériaux.
- **Limite : non identifiée.** P1 seul avant l'arrivée de P2 : 44 à 47 FPS en 1440p, contre 34 à 40 en 4K. Passer de
  4K à 1440p ne donne que +20 % : ni « tout GPU » ni prouvé CPU. Les coûts GPU indépendants de la résolution (ray
  tracing, BVH, ombres) peuvent dominer. Le split lui-même coûte ~5 % (46 → 41-45 FPS). Pour 30 FPS par joueur, il
  faut ~16,7 ms par image au lieu de ~22 ms. Mesure à faire : `LARP_CARD_TIMES=1` (temps de la carte par passe) et
  panneau F9 de VODKA (CPU par thread, occupation du GPU).

#### Clignotements : hypothèses classées, chacune avec son test [hypothèses]

| # | Cause possible | Test qui l'isole |
|---|---|---|
| 1 | Historique DLSS recommencé à chaque image : pas d'accumulation, le jitter change, l'herbe et les détails fins scintillent, l'image est plus douce | Maj+F11 (historique DLSS gardé par vue) |
| 2 | Effets temporels internes du titre (AO, SSR, débruiteurs des ombres et reflets RT, volumétriques, TAA du titre) : leurs historiques contiennent l'autre vue ; avec la caméra précédente par vue, ils reprojettent la mauvaise image | Ctrl+F11 : mode 1 (caméra partagée) puis 2 (coupure à chaque image) ; F10 : ombres RT, qualité des reflets |
| 3 | Occlusion GPU sur la profondeur précédente (l'autre vue) : objets qui apparaissent et disparaissent | mode 2 ; observer le décor lointain |
| 4 | Exposition automatique calculée sur l'autre vue | regarder la luminosité globale de chaque moitié |
| 5 | HUD : étiquettes P1/P2 dessinées dans un plan commun | ne touche que le HUD |

Avec l'historique DLSS gardé, deux risques [hypothèse] : traînées derrière les objets mobiles (vecteurs de 1 tick,
historique de 2 ticks) et anticrénelage moins efficace (chaque vue ne reçoit qu'un échantillon de jitter sur deux).
Ray Reconstruction n'est pas utilisée (`ray_reconstruction=false`).

#### Outils ajoutés pour isoler les causes [compilé, non testé en jeu]

Depuis la 0.8.0 Alpha 1, F11 et ses variantes ne sont compilés qu'avec `/DTWINPORT_LABS_KEYS` (builds Labs) : la version publique n'a que la caméra partagée et le haut/bas.

- **F11** inverse haut/bas et gauche/droite. F9 était pris par le panneau de performance de VODKA (`gameinput.rs`,
  `perf_key`) : conflit. Aucun appui sur F9 n'apparaît dans les journaux des deux essais.
- **Maj+F11** : historique DLSS gardé par vue ou recommencé (lu à chaque image par le runner, sans redémarrage).
- **Ctrl+F11** : caméra précédente du titre, 0 = gardée par vue (défaut), 1 = partagée (comportement d'origine),
  2 = coupure à chaque image (le titre repart à zéro dans tous ses effets temporels liés à la caméra). Native
  `VI_COOP_VIEW_HISTORY`. Chaque changement est écrit dans `shvi.log`.
- `shvi.log` note aussi le champ de vision de P1 dès qu'il change de plus de 2°.

#### Caméra, projection, champ de vision

- **P1** : caméra du jeu et son champ de vision (désormais journalisé). **P2** : orbite de 4,6 m autour de son
  personnage, **champ de vision fixe de 60°** (`story_probe.cpp`). Les deux joueurs n'ont donc pas forcément le même
  champ. À aligner une fois la valeur de P1 connue.
- Pour P2, le rendu (PrepareScene, BuildFrustum) et ApplyView reçoivent le même champ : projection cohérente.
- Chaque moitié est la bande centrale d'un frustum 16:9 symétrique : géométrie correcte (sous-frustum centré),
  mais champ réduit. En haut/bas, chaque vue garde tout le champ horizontal et la moitié du champ vertical (32:9).
  En gauche/droite, l'inverse (8:9).

### 6 quater. Écran 32:9 (5120x1440) : deux vraies vues 16:9 [compilé, non testé en jeu]

But de l'utilisateur : deux vues 2560x1440 côte à côte, chacune avec sa propre projection 16:9, sans recadrer une
image ultrawide.

- Aujourd'hui, `side-by-side` montre la bande centrale (1280x1440, 8:9) d'une image 16:9 : ce n'est pas le but.
- **Option a, écartée** : titre en 5120x1440 (patch ultrawide de VODKA) et `side-by-side`. Chaque moitié serait le
  centre 2560x1440 d'un rendu 32:9. En Hor+ (non vérifié), c'est la même géométrie qu'une vue 16:9. Mais chaque vue
  rendrait deux fois trop de pixels, et c'est précisément un recadrage.
- **Option b, recommandée** : le titre rend chaque vue en 2560x1440, avec sa projection 16:9 normale et son champ de
  vision. Le `present` pose l'image entière dans sa moitié d'une image 5120x1440. Dans le runner, on crée la chaîne
  d'affichage au double de la largeur en mode « split large », on copie l'image entière (sans bande) à x = 0 ou
  x = 2560, et on adapte le chemin de secours. La fenêtre sans bordure se recale déjà sur le rapport de la chaîne
  (`SWAPCHAIN_SIZE`). Frame Generation et framewarp sont coupés dans ce mode. Aucun pixel de plus qu'aujourd'hui.
  La même mécanique donne un vrai haut/bas sur un écran 16:9 (titre en 2560x720 par vue).
- Les trois modes de TwinPort deviennent : **Shared Camera**, **Horizontal Split** (haut/bas), **Vertical Split**
  (gauche/droite, plein écran 32:9).

**Réalisation de l'option b** [compilé, tests unitaires OK, non testé en jeu] :

- Réglage : `twinport-second-view.cfg` = `2 side-by-side whole`, jeu en 2560x1440 (`launch.resolution`). Le mot
  `whole` donne au runner les dispositions 3 (gauche/droite) et 4 (haut/bas) en vues entières.
- Runner (`coopview.rs`, `host.rs`, `planes.rs`) :
  - `coopview::picture` : pendant l'alternance, l'image de la fenêtre fait deux fois la largeur (ou la hauteur) de
    l'image rendue. La chaîne d'affichage est refaite à cette taille (`ResizeBuffers`), et la fenêtre sans bordure
    de VODKA se recale d'elle-même sur ce rapport (`post_refit`) : 5120x1440 remplit l'écran 32:9.
  - `split_region` : en vues entières, toute l'image rendue est copiée à x = 0 (P1) ou x = 2560 (P2).
  - Les plans d'interface du titre, s'il en donne plusieurs, sont dessinés dans la moitié de leur vue, dans l'image
    composée (`planes::record_at`), pour que chaque moitié garde le sien. Avec un seul plan, le HUD est déjà dans
    l'image et suit sa vue.
  - Frame Generation, Frame Warp et le chemin DLSS-FG sont écartés en vues entières (ils travaillent à la taille de
    l'image rendue).
  - Copie de secours (image composée impossible à créer) : la vue courante seule, en haut à gauche, sans son HUD.
- Quand P2 part, l'image revient à 2560x1440 après 30 images, et la fenêtre se recale en 16:9.
- Chaque moitié est l'image entière du titre avec sa projection 16:9 normale. Rien n'est recadré, et aucun pixel
  n'est rendu en plus par rapport au split actuel.
- Limites connues [hypothèses] : F11 en vues entières passe en haut/bas entier (2560x2880), ce qui donne une image
  réduite sur un écran 32:9. La souris du titre ignore la fenêtre élargie (jeu à la manette). Le champ de vision de P2
  reste fixé à 60°.

Pas de Frame Generation en split-screen : elle interpolerait entre deux caméras. Elle n'est pas installée dans le paquet
d'essai.

### 6 quinquies. Quatrième essai (32:9) : image instable, investigation des états temporels

Retour de l'utilisateur : disposition 32:9 validée et conservée. Image injouable : la végétation scintille et vibre,
les textures clignotent, le décor est instable, **même immobile**. Ce n'est ni le FPS ni le flou de mouvement.

**Faits tirés des journaux de l'essai** [essai en jeu] :

- `launcher.log` : « layout set … layout=3 **keep_history=false** ». Pendant tout l'essai, l'historique DLSS de
  chaque vue est donc **recommencé à chaque image**. DLSS rend en 1712x960 puis agrandit en 2560x1440 (preset K,
  sans Ray Reconstruction, deux features : une par vue).
- 21,0 à 21,4 FPS par joueur, p99 ~50 ms ; 256 images de chaque vue, aucune perdue. Exposition automatique DLSS active.
- Le split n'a duré que ~25 s. Maj+F11 et Ctrl+F11 n'ont pas été essayés.

**Carte des états temporels** (« partagé » = une seule instance pour les deux vues) :

| État | Où | Pendant l'alternance | Étiquette |
|---|---|---|---|
| Caméra précédente (pose, projection) | titre, `owner+0x830/0x880` | **par vue** (pont, mode 0) ; partagée (mode 1) ; coupée (mode 2) | [essai en jeu] actif |
| Vecteurs de mouvement, part caméra | titre, à partir de la caméra précédente | justes par vue en mode 0 | [déduit du code] |
| Vecteurs de mouvement, part objets (vent, piétons, voitures) | titre : transformées précédentes des objets, 1 tick | l'historique de la vue a 2 ticks : vecteurs **deux fois trop courts** | [déduit du code, non mesuré] |
| Jitter | runner (réponse aux requêtes FFX), Halton(2,3), 17 phases pour 1712→2560 | 17 est impair : chaque vue parcourt toutes les phases en 34 images. L'hypothèse « une phase sur deux par vue » est **réfutée** | [calcul] |
| Historique DLSS | runner, une feature par vue | **recommencé à chaque image** par défaut : un seul échantillon jitteré par image, biais de mip négatif sans accumulation | [confirmé par le journal] |
| Résolution temporelle propre au titre (`CS_TemporalResolve2_*`) | titre | partagé | [hypothèse] |
| Ombres et reflets RT, débruiteurs (`CS_RaytracingResolve`, `CS_RaytraceShadows_Mixed`, `CS_GenerateShadowMasks_Raytraced`) | titre | partagés : l'historique contient l'autre vue | [hypothèse] |
| Éclairage global (`CS_ScreenProbes_*`, `CS_IrradianceCache_*`) | titre | partagés | [hypothèse] |
| Occlusion ambiante, réflexions écran | titre | partagées | [hypothèse] |
| Ombres en cascade (variantes « CB », peut-être en cache) | titre | cascades placées selon une caméra : se battent si elles sont gardées d'une image à l'autre | [hypothèse] |
| Culling (`CS_BatchCullMeshlets_Prev`, pyramide de profondeur `CS_DepthPyramid*`, `CS_Visibility`) | titre | profondeur et visibilité précédentes = autre vue : objets qui manquent une image | [hypothèse] |
| Fondu des LOD (`CS_LodBlend`) | titre | distance à la caméra différente pour chaque vue : le fondu peut osciller | [hypothèse] |
| Streaming des textures (`CS_ComputeFeedbackList`) | titre | demandes des deux vues mêlées : mips qui changent | [hypothèse] |
| Exposition, tonemap local (`CS_ComputeLuminanceBilateralGrid`) ; exposition DLSS | titre ; feature par vue | adaptation du titre partagée ; DLSS par vue mais recommencée | [hypothèse] |
| Cibles de rendu du titre | titre | toutes en une seule instance ; le runner ne double que la feature DLSS et l'image composée | [code du runner] |

**Compatibilité de l'alternance avec ce moteur** [analyse, à confirmer par le banc] :

Chaque effet temporel du titre suppose une seule caméra continue : un tampon d'historique, et une reprojection depuis la
caméra précédente. En alternance, à l'image N, ce tampon contient la vue de l'autre joueur.

- Mode 0 (caméra précédente par vue) : la reprojection est juste pour la vue courante, mais elle lit un historique qui
  montre l'autre vue. Le résultat est faux. Il varie d'une image à l'autre, même immobile : scintillement.
- Mode 1 (partagée) : la reprojection correspond au contenu du tampon. Elle n'est juste que là où les deux vues voient
  les mêmes surfaces. Avec des vues différentes, presque tout est rejeté : bruit.
- Mode 2 (coupée) : pas d'historique faux, mais tous les effets temporels tombent à un seul échantillon. Les ombres et
  reflets RT sont bruités.

**Conclusion provisoire** : tant que les historiques du titre sont partagés, l'alternance n'est pas compatible avec
une image stable, quel que soit le mode. Corriger DLSS seul ne suffira pas si le banc montre un excès dès que les deux
vues diffèrent.

Architectures possibles :

- **R1, virtualiser par vue** (recommandée si le banc l'impose). Le runner traduit chaque ressource et chaque barrière
  du titre. Il peut donc repérer les ressources lues à l'image N+1 avant d'y être écrites, donc écrites à l'image N :
  ce sont les historiques. Il en garde deux copies et donne à chaque vue la sienne (échange d'adresse, ou copie
  estimée sous 2 ms). Chaque vue retrouve une chaîne temporelle cohérente, comme deux parties entrelacées. Mode 0 et
  historique DLSS gardé s'appliquent tels quels. Restent : les vecteurs des objets mobiles (1 tick au lieu de 2),
  correctibles en les doublant pour la vue, ainsi que la mémoire des historiques ×2.
- **R2, neutraliser** : mode 2, plus effets RT et temporels coupés pendant le split, plus DLSS gardé par vue. C'est
  plus simple mais l'image est plus pauvre, et il n'est pas sûr que tout scintillement disparaisse.
- **R3, rendre deux vues dans une même image du titre**, ou deux instances du jeu : impossible sans réécrire le titre.
  Écartée.

**Banc d'image reproductible** [compilé, tests unitaires OK, non testé en jeu] :

- Plugin, mot `bench` du cfg : seul, sans clone et sans manette. Tant que le banc tourne, aucun joueur ne peut
  rejoindre (Start, menu, Ctrl+1 : refus noté dans le journal). 20 s après l'arrivée en jeu, il enchaîne 11 phases.
  Chaque phase règle DLSS (gardé ou recommencé) et la caméra précédente (mode 0, 1 ou 2). La seconde vue est faite à
  partir de la caméra de P1 (même pose, à 1,5 m et 15°, ou retournée). Chaque phase passe par trois étapes :
  - **stabilisation** : 3,5 s, relancée si une manette est touchée ;
  - **capture** : le plugin dépose `now` dans `LARP_CAPTURE`, et le runner doit le prendre en moins de 3 s. Il capture
    alors 8 images consécutives, la vue avant composition, en pleine résolution ;
  - **vérification** : le plugin attend jusqu'à 12 s les 8 nouveaux `frame-<n>.png` sur le disque. Il contrôle aussi
    que la caméra a bougé de moins de 10 cm et de moins de 1°, sans manette touchée ni caméra d'inactivité.

  `bench-phases.txt` reçoit une ligne par essai : état `ok`, `invalid` ou `failed`, puis les images `first..last` et
  les écarts mesurés. Une phase non valide est refaite une fois. Une pause du jeu relance l'étape en cours. Une petite
  impulsion de visée, au début de chaque phase et toutes les 5 s, écarte la caméra d'inactivité. À la fin, le fichier
  reçoit « # done X/11 valid » et les réglages du cfg sont remis.
- **Panneau en jeu** (haut gauche, superposition ScriptHook), qui indique :
  - le compte à rebours, puis « Phase k/11 : nom — étape » et une barre de progression ;
  - la raison d'un second essai ;
  - à la fin, « Banc terminé — X/11 phases valides », qui reste affiché ;
  - en rouge, une erreur bloquante : `LARP_CAPTURE` absent, seconde vue ou disposition non prises en charge, fichier
    impossible à écrire.

  Le panneau est figé pendant la capture : s'il figurait dans les images, il serait identique de n à n+2. Les captures
  `LARP_CAPTURE_SCENE` sont prises avant la composition, donc a priori sans lui.
- `tools/flicker-stats.py` (dépôt de développement) : pour chaque phase, il prend le meilleur essai et ses images
  `first..last`. Pour chaque vue, il mesure l'écart de luminance entre n et n+2 sur une scène immobile : la moyenne et
  la part de pixels au-delà de 12 et de 24. Il mesure aussi l'écart entre les deux vues (n, n+1) et produit une carte
  `heat-*.png` par phase et par vue. Il affiche l'état de chaque phase et un bilan. Sans phase mesurée, il donne un
  diagnostic et sort avec le code 1.
- `tools/bench-split.ps1` refuse de lancer dans ces cas :
  - un processus VODKA est déjà ouvert ;
  - `larpExe` ne pointe pas sur le paquet ;
  - une empreinte diffère de `hashes.json` ;
  - le plugin ne contient pas ce banc.

  Après la fermeture du jeu, il affiche les lignes du banc de `shvi.log` (copiées dans `bench-log.txt`), puis la mesure.

| Phase | Seconde vue | DLSS | Caméra préc. | Ce que la comparaison isole |
|---|---|---|---|---|
| solo-a, solo-b | aucune | normal | — | référence : vent, DLSS normal, dérive pendant le banc |
| mirror-reset | même pose | recommencé | par vue | alternance avec des historiques du titre cohérents (vues identiques) |
| mirror-keep | même pose | gardé | par vue | mirror-reset − mirror-keep = **part du reset DLSS** |
| near-reset | 1,5 m, 15° | recommencé | par vue | proche de l'essai de l'utilisateur |
| near-keep | 1,5 m, 15° | gardé | par vue | near-keep − mirror-keep = **part des historiques du titre** |
| near-keep-shared | 1,5 m, 15° | gardé | partagée | reprojection d'origine sur un historique voisin |
| turned-reset, turned-keep | retournée | recommencé, gardé | par vue | vues sans rien en commun |
| turned-keep-shared | retournée | gardé | partagée | |
| turned-keep-cut | retournée | gardé | coupée | tous les historiques du titre coupés : bruit à un échantillon |

Règles de décision :

- si mirror-keep ≈ solo et near-keep ≈ solo, le reset DLSS suffit à expliquer le scintillement : garder l'historique
  par défaut ;
- si near-keep ou turned-keep ≫ mirror-keep, les historiques du titre sont en cause : R1 ;
- si turned-keep-cut ≪ turned-keep, couper confirme R1. Il faut alors mesurer ce que la coupure coûte en bruit, pour
  juger si R2 suffit en attendant.

Les cartes `heat-*` montrent où se trouve l'excès : feuillage, ombres, reflets, lointain, contours.

Limites du banc : scène immobile seulement ; 4 images par vue et 3 paires par phase ; la luminance est approchée par le
canal vert. Le vent fait bouger le feuillage même en solo : c'est pour cela que la comparaison se fait toujours
contre solo-a/solo-b.

### 6 sexies. Beta 1 : 32:9 en vues entières sur l'écran 5120x1440 de l'utilisateur [essai en jeu]

- Réglage : `2 side-by-side whole swap-state keep-history`, sortie du jeu 2560x1440 (copie de test). Le runner fait
  une image de 5120x1440 (`layout=3 keep_history=true`), une feature DLSS par vue (1712x960 → 2560x1440).
- Images de l'écran entier : deux vues 16:9 entières, sans recadrage ni étirement. Le HUD natif (radar, appels,
  santé) est dessiné dans chaque moitié : en 32:9, le débordement du HUD dans la moitié de P2 disparaît.
- Stabilité : historique DLSS gardé par vue ; pas de scintillement visible sur 0,8 s de végétation immobile
  (à confirmer à l'œil par l'utilisateur, en mouvement).
- Performances par joueur, deux joueurs immobiles : 20,7 i/s en vues entières contre 19,4 en côte à côte recadré
  à la même sortie ; GPU occupé à 90 % (nvidia-smi) dans les deux cas, et à environ 95 % en solo.
- Avec une sortie 3840x2160 (réglage habituel de l'utilisateur), l'image fait 7680x2160 : même rapport que l'écran,
  elle le remplit après réduction.
- TwinPort.exe écrit `whole` pour Gauche/droite quand l'écran principal fait au moins 3:1 ; le plugin n'applique
  `whole` qu'au côte à côte (le haut/bas choisi en jeu reste recadré). Vérifié en jeu par le chemin du joueur.
- RT on/off (A/B/B/A, `w-rt-*`) : RT matériel ≈ 18 % du duo (19,2 → 22,7 i/s par joueur sans RT), ≈ 5 % du solo.
  Même sans RT, 22 à 23 i/s par joueur : le goulot est le GPU (84 à 95 % occupé) sur deux scènes complètes par
  présentation, peu dépendantes des pixels. Pistes non commencées : partager ce qui ne dépend pas de la caméra
  (BLAS, ombres du soleil) entre les vues.

### 6 septies. 16:9 : vrai rendu par demi-écran, étude Labs (rien dans la Beta)

- Mesure Beta 1 (`px-*`, TESTS.md) : 2,25 fois moins de pixels ne donne que +12 % par joueur. La part du rendu
  proportionnelle aux pixels vaut au plus ≈ 5 ms sur ≈ 24,5 ms. Un rendu 16:9 en 1920x540 par vue (contrat à quatre
  tailles de Codex, R-20261216-01 : sortie, rendu, DLSS, HUD) gagnerait donc de l'ordre de 10 % ; son intérêt est le
  champ de vision (vue entière au lieu d'une bande), pas la vitesse.
- Préalables Labs, dans l'ordre : projection de la vue avant le culling, allocations du titre à la taille de la
  moitié, une feature DLSS par vue à 1920x540, plans d'interface par moitié (déjà faits en vues entières).
- Le haut/bas actuel reste celui de la Beta.

## 7. Risques restants (tous [hypothèse] tant que non essayés)

1. **HUD** : il est dessiné dans un plan séparé, posé sur l'image entière. Il reste donc celui de P1, à cheval sur les deux moitiés.
   Les images de P2 apportent aussi leur HUD : il peut clignoter s'il diffère.
2. **Occlusion GPU** basée sur la profondeur de l'image précédente (celle de l'autre vue) : objets qui apparaissent
   tardivement.
3. **Streaming du monde, LOD et population** centrés sur P1 : si P2 s'éloigne, textures floues ou décor vide.
4. **Son** : un seul auditeur (P1), comme dans la plupart des split-screens.
5. **Routage décalé d'une image** (§3) : il serait visible tout de suite, car les moitiés s'échangeraient.
6. **Champ de vision** : en disposition verticale, chaque joueur voit la moitié du champ horizontal.

### 7 bis. Beta 1 : ce qui a été corrigé, ce qui reste

- **Cheveux et tête décalés sur la vue 2** [essai en jeu, corrigé] : la caméra de scène publiée côté mise à jour restait
  celle de P1 pendant les images de P2. `coop_camera_bridge.inl` publie maintenant celle de P2 avant les images de la vue 2.
  `TWINPORT_SCENE_CAMERA=first` rend l'ancien comportement, pour comparer.
- **Caméra de P2 dans les murs** [essai en jeu, corrigé] : rayon de P2 vers sa caméra, caméra rapprochée devant l'obstacle.
  Le test de forme prend l'option 4 (le verre arrête la caméra). L'option 7, qui traverse le verre, reste celle de la visée.
  Pas de test en véhicule.
- **Visée de P2 en écran partagé** [essai en jeu, corrigé] : une nouvelle visée part de la direction de sa caméra, plus
  de celle de son corps.
- **HUD natif du jeu** [limite connue] : le risque 1 ci-dessus est confirmé. Les invites et notifications du jeu
  appartiennent à un plan 2D plein écran posé après le découpage, donc elles tombent dans la moitié basse ou droite. Le
  HUD de TwinPort (barres, marqueurs, réticules) est dessiné par vue. Relevé en jeu : en haut/bas, radar et nom du
  véhicule dans la moitié de P2, jauge en haut à droite dans celle de P1 ; en gauche/droite, radar dans la moitié de
  P1, notifications du téléphone et jauge dans celle de P2.
- **Côte à côte** [expérimental, essai en jeu] : chaque moitié montre la bande centrale de l'image, soit la moitié du
  champ horizontal. C'est exactement un rendu 8:9 au même champ vertical : proportions justes, pas d'étirement. Un champ
  horizontal plus large demanderait un rendu par vue à la taille de la moitié (non fait).
- **Personnage de l'histoire pour P2** [essai en jeu, limite] : Lucia, tôt dans l'histoire, est recachée par le jeu à
  chaque tick ; `SET_ENTITY_VISIBLE` ne tient pas, P2 devient invisible. Pas une régression de la Beta 1.
- **Changer le découpage en jeu** [essai en jeu] : menu Caméra et affichage > Écran partagé, A. Le runner bascule à chaud
  (`vodka_coop_split_layout`), le plugin réécrit `twinport-second-view.cfg`, TwinPort relit le choix quand le jeu est
  fermé.

## 8. Reporté : LAN streaming

Hors objectif de la 0.4.0. Notes conservées pour plus tard : encodage NVENC directement depuis la texture de chaque vue
(entrée D3D12), transport WebRTC sur le LAN uniquement, navigateur en contexte sécurisé (HTTPS) pour l'API Gamepad
et WebCodecs, manette de P2 injectée dans le pont GameInput (point d'injection à créer). Ce n'est pas du multijoueur
en réseau. La visionneuse externe et sa mémoire partagée restent dans le code comme outil de diagnostic (`viewer`).

## 9. Vérifications et prochaines étapes

| Vérification | Étiquette |
|---|---|
| runner, plugin | [compilé] |
| découpe des moitiés (`split_region`), résumé FPS/1 % low, étiquetage d'une frame jusqu'à son `present` | [test unitaire] |
| split-screen en jeu (deuxième essai) : moitiés fixes, routage P1/P2 | [essai en jeu] OK |
| split-screen en jeu : stabilité de l'image, fluidité | [essai en jeu] **instable, non validé** (§6 bis) |
| caméra précédente par vue (`coop_camera_bridge.inl`) | [essai en jeu] active, image nette caméra immobile (§6 ter) |
| split-screen en jeu (troisième essai) : jouable | [confirmé par l'utilisateur] ; flou en rotation et clignotements restants |
| F11, Maj+F11, Ctrl+F11, journal du champ de P1 | [compilé, tests OK], **non testé en jeu** |
| vues 16:9 sur écran 32:9 (option b, §6 quater), dispositions 3 et 4 | [confirmé par l'utilisateur] disposition validée ; image instable avec `keep_history=false` (§6 quinquies) ; Beta 1 avec historique gardé : [essai en jeu] stable sur 0,8 s, HUD natif par moitié (§6 sexies) |
| historique DLSS recommencé à chaque image pendant le quatrième essai | [confirmé par le journal] |
| banc d'image (`bench`, `flicker-stats.py`, `bench-split.ps1`) | premier lancement sans mesure (un second joueur a rejoint) ; banc refait auto-vérifié, avec panneau : [compilé, tests unitaires OK], **non testé en jeu** |

1. Banc d'image (`TESTS.md` de développement, « Essai à deux », étape 12) : une partie, sans manette.
2. Selon les mesures : historique DLSS gardé par défaut, ou R1 (historiques du titre par vue), ou les deux.
3. Aligner le champ de vision de P2 sur celui de P1.
