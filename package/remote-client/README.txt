TwinPort Remote client 0.9.0 - join a friend's game as player 2
======================================================================
(Français plus bas)

For the friend who JOINS. You need neither GTA VI, nor VODKA, nor TwinPort.
Nothing to install: one program, TwinPortClient.exe.

You need
- Windows 10 or 11 (64-bit), an Xbox controller (XInput);
- to be on the SAME LOCAL NETWORK as the host (same router, a cable is best).
  Playing over the Internet, even with a VPN, does not work yet.

Join
1. Extract this ZIP and open TwinPortClient.exe. The program is not
   code-signed: if SmartScreen warns, click "More info" then "Run anyway".
   If Windows Firewall asks, allow it on private networks only.
2. The host starts the game in "Co-op - Remote" mode. Their game shows up in
   your window ("Game found").
3. First time only: ask the host for the invitation (TwinPort > Options >
   Copy the Remote invitation). Click "Join", paste it, click the big
   "Join" button. It is valid 3 minutes and works once; your PC is then
   remembered. Send it privately: whoever has it can join.
4. Next times: click "Play", or press A.
5. Once the host's game is on screen, press START on your controller.

F11: full screen. Esc: back. M: sound on or off. Keep the window in front: the controller is
read only then.

Good to know
- The window is in English, or in French when Windows is in French.
- You hear the host's game and feel your own character's vibration. The host
  needs TwinPort 0.9.0 for both.
- 1280x720 picture; one remote player, always player 2.
- Experimental: tested on one PC so far, not between two PCs.
- Game not found? Same network on both PCs, network set to "Private" in
  Windows. Otherwise "Join", then type the host's local address
  (192.168.x.x) in the second box, with an invitation.
- Forget the hosts: delete the folder %LOCALAPPDATA%\TwinPort Labs.

Full guide: https://github.com/tadikwa/twinport/blob/v0.9.0/docs/REMOTE.md


FRANÇAIS
--------
Pour l'ami qui REJOINT. Il ne faut ni GTA VI, ni VODKA, ni TwinPort.
Rien à installer : un seul programme, TwinPortClient.exe.

Il faut
- Windows 10 ou 11 (64 bits), une manette Xbox (XInput) ;
- être sur le MÊME RÉSEAU LOCAL que l'hôte (même box, câble de préférence).
  Jouer par Internet, même avec un VPN, ne marche pas encore.

Rejoindre
1. Extraire ce ZIP et ouvrir TwinPortClient.exe. Le programme n'est pas
   signé : si SmartScreen prévient, « Informations complémentaires » puis
   « Exécuter quand même ». Si le pare-feu demande, autoriser les réseaux
   privés seulement.
2. L'hôte lance le jeu en mode « Coop - Remote ». Sa partie apparaît
   dans la fenêtre (« Partie trouvée »).
3. La première fois : demander l'invitation à l'hôte (TwinPort > Options >
   Copier l'invitation Remote). Cliquer sur « Rejoindre », la coller, cliquer
   sur le grand bouton « Rejoindre ». Elle est valable 3 minutes et sert une
   fois ; le PC est ensuite reconnu. L'envoyer en privé : qui l'a peut entrer.
4. Les fois suivantes : « Jouer », ou A sur la manette.
5. Quand la partie de l'hôte est à l'écran, appuyer sur START.

F11 : plein écran. Échap : retour. M : son coupé ou remis. Garder la fenêtre
au premier plan : la manette n'est lue que dans ce cas.

À savoir
- Le son du jeu de l'hôte et les vibrations de votre personnage arrivent
  jusqu'à vous. Il faut TwinPort 0.9.0 chez l'hôte pour les deux.
- Image en 1280x720 ; un seul joueur distant, toujours le joueur 2.
- Expérimental : essayé sur un seul PC, pas encore entre deux PC.
- Partie introuvable ? Même réseau sur les deux PC, réseau « Privé » dans
  Windows. Sinon « Rejoindre », puis l'adresse locale de l'hôte
  (192.168.x.x) dans la deuxième case, avec une invitation.
- Oublier les hôtes : supprimer le dossier %LOCALAPPDATA%\TwinPort Labs.


LICENCES
--------
TwinPortClient.exe: TwinPort code under MIT (LICENSE.txt), packed with Python
and the components listed in THIRD_PARTY_NOTICES.md ("TwinPort Remote client");
their texts are in licenses\. The bundled FFmpeg libraries are GPL-2.0-or-later.
Complete sources: TwinPort-0.9.0-source.zip on the release page.
TwinPort is not made by the VODKA authors and is not affiliated with or endorsed
by Rockstar Games or Take-Two Interactive. It contains no game file.
