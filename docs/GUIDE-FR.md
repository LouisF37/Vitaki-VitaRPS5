# Le guide de VitaPlay

VitaPlay affiche sur la PS Vita les jeux d'une PS5 ou d'une PS4, à la maison ou, pour une PS5, par Internet. Ce guide
décrit la version **0.1.28** (22 décembre 2026). La version installée s'affiche dans *Help > About*. L'appli est en
anglais pour l'instant : le guide garde les noms qu'elle affiche.

In English: [GUIDE.md](GUIDE.md) · Le parcours, version par version : [HISTORIQUE.md](HISTORIQUE.md)

- [Installer](#installer) · [Premier lancement](#premier-lancement) · [Les boutons](#les-boutons) · [Les sections](#les-sections)
- [Pendant le jeu](#pendant-le-jeu) · [Réglages](#réglages) · [Jouer loin de chez soi](#jouer-loin-de-chez-soi)
- [Quand ça ne va pas](#quand-ça-ne-va-pas) · [Mesurer et comparer](#mesurer-et-comparer) · [Les fichiers sur la Vita](#les-fichiers-sur-la-vita)

## Installer

1. Téléchargez `VitaPlay-<version>.vpk` sur la page [Releases](https://github.com/LouisF37/VitaPlay/releases). Le
   [README](../README.md#which-version) dit laquelle. Le fichier `-symbols.elf` ne sert qu'à lire les plantages.
2. Copiez-le sur la Vita et installez-le avec VitaShell.

VitaPlay a sa propre bulle et son propre dossier (`ux0:data/VitaPlay`) : il s'installe à côté de VitaRPS5 sans y
toucher. Au premier lancement, il copie les réglages de VitaRPS5 s'ils existent. Une nouvelle version s'installe
par-dessus l'ancienne : consoles, réglages et parties restent.

## Premier lancement

La Vita doit être connectée au même compte PSN que la console, et au même réseau.

1. **Sur la console**, activez la lecture à distance et demandez un code. PS5 : *Paramètres > Système > Lecture à
   distance*, activez-la, puis *Associer un appareil*. PS4 : *Paramètres > Paramètres de connexion de la lecture à
   distance > Ajouter un périphérique*.
2. **Sur la Vita**, choisissez *Add console*. VitaPlay cherche les consoles du réseau : choisissez la vôtre, ou *Enter
   an IP address*.
3. **Saisissez le code**, huit chiffres, puis *Pair*. C'est à faire une seule fois.

![La saisie du code](screenshots/add-pair.png)

Pour réveiller la PS5 depuis la Vita : *Paramètres > Système > Économie d'énergie > Fonctionnalités disponibles en mode
repos*, activez *Rester connecté à Internet* et *Activer la mise sous tension de la PS5 depuis le réseau*.

## Les boutons

Les mêmes sur tous les écrans, et rappelés en bas :

| Bouton | Effet |
|---|---|
| Flèches | se déplacer, rien d'autre |
| ✕ | choisir, ouvrir, activer ou désactiver |
| ○ | revenir ; depuis une section, au menu |
| △ | les réglages rapides |
| □ | les options de la console |
| L, R | changer de section, ou d'onglet dans Settings |

Tout se fait aussi au doigt. *Controller > Circle Confirms* échange ✕ et ○.

## Les sections

**Consoles.** La grande carte est la console que *Connect* lance, ou réveille. Dessous, toutes vos consoles. Une
console absente de ce réseau garde sa carte, avec ce qu'il faut faire pour la joindre. △ ouvre *Quick settings* :
qualité, les deux débits, affichage et statistiques, sans quitter l'accueil. □ ouvre les options de la console :
l'appairer de nouveau, changer son icône.

![Consoles](screenshots/consoles.png)

**Sessions.** Une ligne pour chaque partie de trente secondes ou plus. Les deux chiffres de droite sont le débit visé
par la PS5, au début et à la fin : si le second est bien plus bas, l'image s'est dégradée en route.

![Sessions](screenshots/sessions.png)

**Controller**, **Settings** et **Help** : les deux premiers sont décrits plus bas ; le troisième tient l'essentiel en
six sujets.

## Pendant le jeu

| Geste | Effet |
|---|---|
| **L + R + Start**, ou **trois doigts** sur l'écran | le menu en jeu |
| **L + R + Select**, maintenus | couper ou rétablir le micro |
| **Select + Start** | la touche PS |
| Écran avant | le pavé tactile |
| Pavé arrière, à gauche · à droite | L2 · R2 |
| **L + □** · **R + ○** | L3 · R3 |

![Le menu en jeu](screenshots/stream-menu.png)

| Menu en jeu | |
|---|---|
| Resume | revenir au jeu |
| Statistics | *Off*, *Light* (léger), *Full* (complet) |
| Display | *Smooth* (fluide), *Lowest latency* (délai minimal), *Current* (comme VitaRPS5) |
| Measure delay | dans un menu de la PS5, appuyez à gauche ou à droite environ une fois par seconde : après vingt appuis, le temps entre un appui et son image, et la part de la Vita |
| Loss reports | ce que la PS5 apprend des paquets perdus ([Réglages](#réglages)) |
| Auto relaunch | se reconnecter tout seul quand le débit s'est effondré |
| Relaunch now | se reconnecter tout de suite, en pleine qualité ; le jeu continue |
| Quit stream | deux appuis |

Le jeu ne reçoit rien tant que le menu est ouvert.

**Lire les statistiques.** *Shown* : les images affichées par seconde. *Real delay* : du premier paquet de l'image
jusqu'à l'écran, sur la Vita seulement. *Bitrate* : le débit reçu, puis celui que vise la PS5. *Round trip* :
l'aller-retour jusqu'à la PS5. *Damaged* : les images irréparables sur la dernière minute. *Wi-Fi* : le signal et le
canal.

![Les statistiques complètes](screenshots/statistics.png)

## Réglages

Commencez par les valeurs marquées *Recommended*. Ce qui compte le plus :

| Réglage | Conseil |
|---|---|
| Quality Preset | **540p** : l'écran même de la Vita, plus rapide à décoder et plus vite remis d'une perte |
| FPS Target | **60 FPS** (30 au départ) |
| Latency Mode | le débit à la maison. *Max* (6 Mbit/s) pour commencer ; *Max+* (8) ou *Extreme* (10) près de la box |
| Away Bitrate | *Auto*, trois quarts de celui de la maison ; un cran plus bas si l'image se fige |
| Display Mode | **Smooth** pour la fluidité, *Lowest Latency* pour le délai le plus court |
| Statistics | *Light* pour surveiller sans remplir l'écran |

**Controller.** Trois dispositions ; *Edit Layout* choisit ce qu'envoie chaque bouton et chaque zone tactile.
*Microphone* et *Motion Deadband* sont désactivés par défaut.

**Appearance.** Le fond, l'un des cinq thèmes de couleur, les animations, les sons des menus.

**Advanced** regroupe les options en test. Les valeurs par défaut viennent des mesures ; n'en changez qu'une à la fois.

| Option | Par défaut | Effet |
|---|---|---|
| Long Decode Queue | activé | les images d'un gel du Wi-Fi sont décodées, pas jetées |
| Two-Step Decoder | activé | chaque image sort du décodeur dès qu'elle est prête |
| Heartbeat Reply | activé | la PS5 mesure le vrai aller-retour, et son débit tient |
| Smooth Catch-up | activé | *Smooth* ne reste pas en retard d'un rafraîchissement |
| Faster Input | activé | boutons et sticks partent plus tôt |
| Motion During Loss | activé | le mouvement continue pendant qu'une image est incomplète, avec quelques défauts |
| Loss Reports | All | *Sustained only* cache à la PS5 les petits accidents du Wi-Fi |
| Auto Relaunch | désactivé | se reconnecte quand le débit est resté bas une minute |
| Late Packet Wait | désactivé, test | attend jusqu'à 16 ms les derniers morceaux d'une image |
| Extend Damage Reports | désactivé, test | redemande une image propre |
| Decoder Catch-up | désactivé, test | rattrape une image après une rafale |
| Faster Internet Connect | désactivé, test | moins d'attentes avant un stream par Internet |
| Resend Inputs | désactivé, test | un appui ou un relâchement perdu est renvoyé |
| Smooth Late Draw | désactivé | a un défaut connu : laissez-le désactivé |

## Jouer loin de chez soi

Pour une PS5 seulement, déjà appairée à la maison.

**Avant de partir**

1. Sur la PS5 : le mode repos avec *Rester connecté à Internet* et *Activer la mise sous tension de la PS5 depuis le
   réseau*, comme au [premier lancement](#premier-lancement). Ne l'éteignez pas complètement.
2. Sur la Vita, *Settings > Account > PlayStation Network* : scannez le code avec un téléphone, connectez-vous, copiez
   toute l'adresse de la page d'arrivée, puis ✕ pour la coller.
3. Activez *Play over the Internet* sur la même page.

![Une console absente de ce réseau](screenshots/away.png)

**Sur place**, la console affiche *Internet* : appuyez sur *Connect*. La première image met jusqu'à une minute.

**« This network blocks the direct link to your PS5 ».** La Vita et la PS5 cherchent un passage direct entre elles, et
certains réseaux ne le permettent pas. Un autre Wi-Fi ou un partage de connexion marche souvent. Sinon, ouvrir les
ports de la lecture à distance sur la box **de la maison** leur donne ce passage :

| Protocole | Ports | Vers |
|---|---|---|
| TCP | 9295 | l'adresse locale de la PS5 |
| UDP | 9296, 9297, 9302, 9303 | l'adresse locale de la PS5 |

- Donnez d'abord à la PS5 une adresse locale fixe dans la box, sinon les règles ne viseront plus rien après un
  redémarrage.
- Une PS5 a deux adresses, l'une par câble et l'autre en Wi-Fi : prenez celle par laquelle elle est vraiment connectée.
- Ces règles laissent Internet atteindre le service de lecture à distance de la PS5, qui ne lance un jeu
  que pour un appareil appairé. Retirez-les quand vous n'en avez plus besoin.

## Quand ça ne va pas

| Ce que vous voyez | Quoi faire |
|---|---|
| La console n'est pas trouvée | même réseau, PS5 allumée ou en mode repos, lecture à distance activée ; sinon *Enter an IP address* |
| Appairage refusé, CE-110032-7 | la Vita et la PS5 n'ont pas le même compte PSN ; *Settings > Account > Read Account ID Again* |
| L'image se fige | approchez-vous de la box : sous 50 % de signal (*Settings > Network*), les gels sont fréquents. Bluetooth coupé, économie d'énergie du Wi-Fi désactivée dans les paramètres de la Vita |
| L'image s'est dégradée avec le temps | menu en jeu, *Relaunch now* |
| L'image est en retard | *Lowest Latency*, 540p, et *Measure delay* pour savoir quel côté est lent |
| De petits carrés dans les scènes sombres | un débit plus haut si le Wi-Fi le permet |
| Repartir de zéro | supprimez `ux0:data/VitaPlay/chiaki.toml` (il faudra appairer de nouveau) |

VitaPlay n'est pas VitaRPS5 : merci de ne pas signaler ses problèmes à l'auteur de VitaRPS5.

## Mesurer et comparer

Pour savoir si un réglage change quelque chose, jouez trois fois **dix minutes au même endroit du même jeu** : sans,
avec, puis sans. Changez un seul réglage à la fois, depuis le menu en jeu ou *Settings > Advanced*, sans fermer
VitaPlay : un seul journal contient alors tout le test.

Les journaux sont dans `ux0:data/VitaPlay/logs`. Pour les récupérer, ouvrez VitaShell, appuyez sur Select, et tapez
l'adresse affichée (`ftp://…:1337`) dans un logiciel FTP sur un ordinateur ou un téléphone du même Wi-Fi.

## Les fichiers sur la Vita

| Dans `ux0:data/VitaPlay/` | |
|---|---|
| `chiaki.toml` | les réglages, les consoles appairées et la connexion PSN : **ne le partagez jamais** |
| `sessions.txt` | l'historique des parties |
| `logs/` | un journal par lancement ; les adresses Internet publiques sont masquées |
