"""Client texts: written in French in the code, shown in English unless Windows is in French."""
import ctypes
import os

EN = {
    "Déconnexion": "Disconnect",
    "Rejoindre": "Join",
    "Jouer": "Play",
    "JOUER": "PLAY",
    "Ton ami lance la partie. Tu la rejoins, manette en main.": "Your friend starts the game. You join, controller in hand.",
    "Rejoindre une partie": "Join a game",
    "Invitation reçue de l’hôte (une seule fois par PC)": "Invitation from the host (once per PC)",
    "Adresse de l’hôte · seulement à travers un VPN": "Host address · only through a VPN",
    "Paramètres avancés": "Advanced settings",
    "Hôte": "Host",
    "Échap : retour · F11 : plein écran · la barre se cache pendant le jeu":
        "Esc: back · F11: full screen · M: sound · the bar hides while you play",
    "Échap : retour · F11 : plein écran · M : son · la barre se cache pendant le jeu":
        "Esc: back · F11: full screen · M: sound · the bar hides while you play",
    "Manette prête · A pour jouer": "Controller ready · A to play",
    "Branchez une manette Xbox (XInput)": "Plug in an Xbox controller (XInput)",
    "Aucun réseau IPv4 privé disponible.": "No private IPv4 network available.",
    "Stockage local illisible. Consultez le mode d’emploi pour réappairer.": "Local storage unreadable. See the guide to pair again.",
    "Prêt. Appuyez sur Jouer ou sur A.": "Ready. Press Play or A.",
    "Premier essai avec cet hôte : Rejoindre, puis collez l’invitation.": "First time with this host: Join, then paste the invitation.",
    "Adresse : collez aussi l’invitation copiée sur l’hôte.": "Address: also paste the invitation copied on the host.",
    "Connexion…": "Connecting…",
    "Appairage…": "Pairing…",
    "P{} · connecté": "P{} · connected",
    "Image illisible, voir le journal du client.": "Unreadable picture, see the client log.",
    "Impossible de négocier le flux. Vérifiez le réseau local.": "The stream could not be set up. Check the local network.",
    "Image en attente · commandes au repos": "Waiting for the picture · controls at rest",
    "P{} · manette reçue · {} états": "P{} · controller received · {} states",
    "Commandes au repos · branchez une manette XInput": "Controls at rest · plug in an XInput controller",
    "Cet appareil a été révoqué. Réappairez-le sur l’hôte.": "This device was revoked. Pair it again on the host.",
    "Cet appareil est déjà connecté.": "This device is already connected.",
    "Les trois places sont occupées.": "All three seats are taken.",
    "Identité TLS de l’hôte refusée.": "The host’s TLS identity was refused.",
    "Hôte inaccessible ou identité TLS refusée.": "Host unreachable, or its TLS identity was refused.",
    "La partie ne répond plus depuis 2 minutes. Vérifiez que le jeu tourne, puis Rejoindre.":
        "The game has not answered for 2 minutes. Check that it is running, then Join.",
    "Reconnexion automatique…": "Reconnecting…",
    "Commandes au repos": "Controls at rest",
    "Partie trouvée : {}": "Game found: {}",
    "Recherche d’une partie sur le réseau…": "Looking for a game on the network…",
    "Sur le même réseau, la partie apparaît seule. Sinon : Rejoindre.":
        "On the same network the game shows up by itself. Otherwise: Join.",
    "Déconnexion…": "Disconnecting…",
    "aucune": "none",
    "hôte      {}": "host        {}",
    "adresse   {}": "address     {}",
    "identité  {}": "identity    {}",
    "vidéo     {}": "video       {}",
    "son       {}": "sound       {}",
    "manette   {}": "controller  {}",
    "état      {}": "state       {}",
    "coupé": "muted",
    "actif": "on",
    "{} im/s": "{} fps",
    # client_core
    "Collez l’invitation TwinPort copiée sur l’hôte.": "Paste the TwinPort invitation copied on the host.",
    "Cette invitation identifie un autre hôte.": "This invitation is for another host.",
    "L’identité publique de cet hôte est indisponible.": "This host’s public identity is unavailable.",
    "Réponse d’identité trop volumineuse.": "Identity answer too large.",
    "L’empreinte de l’hôte ne correspond pas à l’invitation.": "The host’s fingerprint does not match the invitation.",
    "Invitation utilisée, expirée ou refusée. Copiez une invitation récente.":
        "Invitation used, expired or refused. Copy a recent one.",
    "Impossible de confirmer l’inscription de ce client.": "This client’s registration could not be confirmed.",
}
FRENCH = (os.environ.get("TWINPORT_CLIENT_LANG") or
          ("fr" if ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3FF == 0x0C else "en")) == "fr"


def T(text, *values):
    if not FRENCH:
        text = EN.get(text, text)
    return text.format(*values) if values else text
