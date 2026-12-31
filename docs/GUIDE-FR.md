# Le guide de VitaPlay

VitaPlay affiche sur la PS Vita les jeux d'une PS5 ou d'une PS4, à la maison ou, pour une PS5, par Internet. Ce guide
décrit la version <!-- current -->**0.1.37** (31 décembre 2026)<!-- /current -->. La version installée s'affiche dans *Help > About*. L'appli est en
anglais pour l'instant : le guide garde les noms qu'elle affiche.

In English: [GUIDE.md](GUIDE.md) · Le parcours, version par version : [HISTORIQUE.md](HISTORIQUE.md)

- [Installer](#installer) · [Premier lancement](#premier-lancement) · [Les boutons](#les-boutons) · [Les sections](#les-sections)
- [Se connecter](#se-connecter) · [Pendant le jeu](#pendant-le-jeu) · [Réglages](#réglages) · [Jouer loin de chez soi](#jouer-loin-de-chez-soi)
- [Quand ça ne va pas](#quand-ça-ne-va-pas) · [Mesurer et comparer](#mesurer-et-comparer) · [Les fichiers sur la Vita](#les-fichiers-sur-la-vita)

## Installer

1. Téléchargez `VitaPlay-<version>.vpk` sur la page [Releases](https://github.com/LouisF37/VitaPlay/releases). Le
   [README](../README.md#which-version) dit laquelle. Le fichier `-symbols.elf` ne sert qu'à lire les plantages.
2. Copiez-le sur la Vita et installez-le avec VitaShell.

VitaPlay a sa propre bulle et son propre dossier (`ux0:data/VitaPlay`) : il s'installe à côté de VitaRPS5 sans y
toucher. Au premier lancement, il copie les réglages de VitaRPS5 s'ils existent. Une nouvelle version s'installe
par-dessus l'ancienne : consoles, réglages et parties restent.

**Les versions suivantes** s'annoncent toutes seules : une fois par jour, *Consoles* dit quand il y en a une, et *Download*
la range dans `ux0:downloads/` si vous avez ce dossier, sinon dans celui de VitaShell, `ux0:download/` ; rien d'autre n'y
est touché. Fermez VitaPlay, ouvrez VitaShell, allez dans ce dossier et appuyez sur ✕ sur le fichier.
Pour regarder tout de suite : *Settings > Advanced > Check for updates*.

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
| □ | les options de la console ; dans *Sessions*, en supprimer une |
| L, R | changer de section, ou d'onglet dans Settings |

Tout se fait aussi au doigt. *Controller > Circle confirms* échange ✕ et ○.

## Les sections

**Consoles.** La grande carte est la console que *Connect* lance, ou réveille, à la maison comme ailleurs. Dessous, toutes
vos consoles. △ ouvre *Quick settings* : profil, les deux débits, affichage et statistiques, sans quitter cette page.

![Consoles](screenshots/consoles.png)

□ ouvre les options de la console :

| Option | |
|---|---|
| Connect via | un seul chemin, pour cette connexion : réseau de la maison, lien direct ou PlayStation |
| Direct address | l'adresse Internet de chez vous : apprise toute seule, ou saisie. Elle n'est jamais affichée |
| Rename, Change icon | son nom et son icône sur cette Vita |
| Pair again | l'appairer de nouveau, quand elle refuse la connexion |
| Remove this console | l'oublier, avec son appairage |

![Les options d'une console](screenshots/console-options.png)

Un avis en haut dit quand *l'économie d'énergie du Wi-Fi* ou le *Bluetooth* est activé dans les paramètres de la Vita :
coupez les deux pour jouer.

**Sessions.** Une ligne pour chaque partie de trente secondes ou plus. Les deux chiffres de droite sont le débit visé
par la PS5, au début et à la fin : si le second est bien plus bas, l'image s'est dégradée en route. □ supprime une session,
un test par exemple, de la page et de ses moyennes.

![Sessions](screenshots/sessions.png)

**Controller**, **Settings** et **Help** : les deux premiers sont décrits plus bas ; le troisième tient l'essentiel en
quelques sujets.

## Se connecter

*Connect* cherche la console sur votre réseau, puis va tout droit à votre box, puis passe par PlayStation. La page dit quel
chemin est essayé. ○ abandonne tout de suite.

![La connexion](screenshots/connecting.png)

- Quand rien ne marche, une carte donne les chemins essayés, ce que chacun a répondu, et quoi faire.
- Si le profil de la PS5 a un **code secret**, ses quatre chiffres sont demandés. Ils ne sont jamais écrits sur la Vita, et
  sont oubliés au retour à *Consoles*.
- *Settings > Stream > Connect at launch* va droit à la dernière console à l'ouverture de VitaPlay ; n'importe quel bouton
  l'arrête. La page de VitaPlay sur la Vita a un bouton *Connect to my console* qui le fait une fois.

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
| *(en haut)* | l'heure, le temps joué, la batterie et ce qu'il en reste |
| Resume | revenir au jeu |
| PS button · Touchpad click | la touche PS et le clic du pavé tactile |
| Display | *Smooth* (fluide), *Lowest latency* (délai minimal), *As VitaRPS5* (comme VitaRPS5) |
| Statistics | *Off*, *Light* (léger), *Full* (complet) |
| Bitrate | un autre débit tout de suite : le jeu se reconnecte, environ 3 secondes, et le choix est gardé |
| Restore full quality | se reconnecter tout de suite, en plein débit, quand l'image est devenue floue ; le jeu continue |
| Tests | *Measure delay* (plus bas) et les options en test, à comparer sans quitter le jeu |
| Quit stream | deux appuis |

Le jeu ne reçoit rien tant que le menu est ouvert.

**Les alertes.** Une ligne en bas à gauche dit ce qui ne va pas et quoi faire : Wi-Fi faible, Internet lent, Wi-Fi encombré,
console en retard, image dégradée, batterie basse. *Settings > On screen > Alerts during the game* les coupe, sauf celles de
la batterie.

**Measure delay.** Dans un menu de la PS5, appuyez à gauche ou à droite environ une fois par seconde : après vingt appuis,
vous avez le temps entre un appui et son image, et la part de la Vita : réception, décodeur, attente de l'écran. Le dernier
résultat reste dans *Tests*.

**Lire les statistiques.** *Shown* : les images affichées par seconde. *Real delay* : du premier paquet de l'image
jusqu'à l'écran, sur la Vita seulement. *Bitrate* : le débit reçu, puis celui que vise la PS5. *Round trip* :
l'aller-retour jusqu'à la PS5. *Damaged* : les images irréparables sur la dernière minute. *Wi-Fi* : le signal et le
canal.

![Les statistiques complètes](screenshots/statistics.png)

## Réglages

**Stream** tient ce qui compte le plus. Commencez par un **profil** : un seul choix règle les cinq réglages dessous.

| Profil | Image | Débit à la maison | Affichage |
|---|---|---|---|
| **Smooth** (conseillé) | 540p, 60 images/s | 8 Mbit/s | chaque image, une par rafraîchissement |
| Lowest latency | 540p, 60 images/s | 8 Mbit/s | la plus récente, tout de suite |
| Weak Wi-Fi | 540p, 60 images/s | 3 Mbit/s | comme *Smooth* |
| Custom | les vôtres | le vôtre | le vôtre |

![Settings](screenshots/settings.png)

| Réglage | Conseil |
|---|---|
| Quality | **540p** : l'écran même de la Vita, plus rapide à décoder et plus vite remis d'une perte |
| Frame rate | **60 fps** |
| Bitrate at home | de 3 à 20 Mbit/s, voir plus bas |
| Bitrate away | *Auto*, trois quarts de celui de la maison, 10 au plus, ou une valeur de la même liste |
| Display | **Smooth** pour la fluidité, *Lowest latency* pour le délai le plus court |
| Bitrate for each Wi-Fi | garde les deux débits pour chaque Wi-Fi, et les remet avec lui. Désactivé par défaut |
| Sound volume | 125 ou 150 % pour un jeu qui reste trop bas ; les sons les plus forts sont retenus |

**Quel débit ?**

| | Pour |
|---|---|
| 3 Mbit/s | un Wi-Fi très faible, loin de la box |
| 5 Mbit/s | le partage de connexion d'un téléphone, un Wi-Fi faible |
| **8 Mbit/s** | le choix habituel |
| 10 Mbit/s | un bon Wi-Fi |
| 15 Mbit/s | un très bon Wi-Fi, moins de carrés dans les scènes chargées. Avec *Light reception* |
| 20 Mbit/s | à côté de la box, pour les jeux à 60 images/s. Avec *Light reception* |

Loin de la box, un débit élevé ne rend pas l'image floue, il l'arrête : les paquets attendent leur tour. Si le signal est
faible pour le débit choisi, *Connect* le dit et en propose un plus bas, pour cette fois.

**On screen** : les statistiques, les alertes, les rappels. **Account** : la connexion PSN et le Wi-Fi de la Vita.
**Appearance** : le fond, l'un des cinq thèmes de couleur, les animations, les sons des menus.

**Controller**, dans le menu : trois dispositions ; *Edit layout* choisit ce qu'envoie chaque bouton et chaque zone tactile.
*Microphone* et *Steady motion sensor* sont désactivés par défaut. *Stick dead zone*, 5, 10 ou 15 %, sert à un stick qui
dérive : le personnage marche tout seul.

**Advanced** tient ce que la plupart des joueurs laissent tel quel :

| Option | Par défaut | Effet |
|---|---|---|
| Motion during loss | activé | le mouvement continue pendant qu'une image est incomplète, avec quelques défauts |
| Loss reports | All | ce que la PS5 apprend des paquets perdus. *Sustained only* lui cache les petits accidents du Wi-Fi |
| Auto relaunch | désactivé | se reconnecte quand le débit est resté bas une minute |
| Session log | activé dans les bêtas | de quoi comprendre ce qui n'a pas marché |
| Game in the log | | la console ne dit pas quel jeu tourne : tapez son nom pour retrouver ses journaux |
| Send logs to a phone | | voir [Mesurer et comparer](#mesurer-et-comparer) |
| Test options | | les options en cours de mesure : n'en changez qu'une à la fois |

**Test options.** Celles qui sont activées ont réussi leur test. Les autres peuvent aider, ou pas. *Automatic test* en
essaie une pour vous pendant que vous jouez, une demi-heure, puis montre ce qu'elle a changé et demande quoi garder :

| Option | Par défaut | Effet |
|---|---|---|
| Reconnect when late | désactivé | quand un Wi-Fi faible garde l'image et le son une seconde en retard, se reconnecte à un débit plus bas. *Restore full quality* le remonte |
| Keep damaged pictures | désactivé | montre les morceaux reçus d'une image irréparable |
| Sound reserve | désactivé | une autre sortie pour le son, celle de VitaMoon : elle garde d'avance ce que demande le réseau |
| Skip the network test | désactivé | par le lien direct, environ 1,5 s de moins pour se connecter à une console déjà mesurée |
| 25 Mbit/s | désactivé | l'ajoute aux débits |
| Reconnect without picture | désactivé | se reconnecte quand aucune image n'arrive depuis 5 s, ou plus rien du tout depuis 10 s |
| Lighter network wait, Foretold decoder wait, Paced buttons, Lighter statistics | désactivé | la même partie avec moins de travail pour le processeur. À essayer ensemble : le log mesure chacun à part |
| PS5 request | As usual | demande la partie à la PS5 autrement, pour voir si elle répond plus vite : *Fast sending*, *Declared bitrate*, *Sony's settings*, *DualSense*. Si elle refuse, la partie continue comme d'habitude |
| Split picture | désactivé | un essai d'une minute pour le log, qui peut casser l'image : dans les menus de la PS5, pas en jeu. Il s'éteint tout seul |
| Late packet wait | désactivé | attend jusqu'à 16 ms les derniers morceaux d'une image |
| Smooth late draw | désactivé | dans *Smooth*, jusqu'à 15 ms de délai en moins. *Direct* montre l'image du décodeur sans la puce graphique, en 540p : à choisir avant la partie |
| Skip repeated pictures | désactivé | dans *Smooth*, moins de délai dans les jeux à 30 images/s, avec un mouvement moins régulier |
| Decoder catch-up | désactivé | rattrape une image après une rafale |
| Extend damage reports | désactivé | redemande une image propre, après 0,5 ou 0,2 s |
| Damage report only | désactivé | laisse la PS5 réparer une image abîmée, sans en demander une entière |
| Patient picture request | désactivé | attend la réponse de la PS5 avant de demander une deuxième fois |
| Exact loss count | désactivé | ne déclare pas perdu un paquet qui était seulement en retard |
| Quiet heartbeat | désactivé | répond aux battements de la PS5 et n'en envoie pas d'autre |
| Faster resend | désactivé | un message perdu repart après 50 ms au lieu de 190 |
| Picture without smoothing | désactivé | la même image, moins de travail pour la puce graphique |
| Draw margin | 7 ms | à 5 ms, *Smooth late draw* montre une image plus fraîche, environ 2 ms de moins. Seulement avec *Picture without smoothing*. *Automatic* suit le temps que prend un dessin : le bon choix à 111 MHz |
| Picture thread | désactivé | sort chaque image du décodeur dès qu'elle est prête |
| Low delay decoder | désactivé | le mode à délai court du décodeur, comme dans l'appli de Sony |
| Faster display | désactivé | prend chaque image et chaque appui un peu plus tôt : 1 ou 2 ms |
| Light reception | désactivé | le même travail sur les paquets du réseau avec moins de processeur, pour les hauts débits et les vitesses basses |
| Speed | 444 / 222 MHz | le processeur et la puce graphique : plus bas, la Vita chauffe moins, dure plus et l'écran peut être plus lumineux |
| Faster connect | désactivé | environ 2 s de moins à la maison, environ deux fois moins de temps par PlayStation |
| Resend inputs | désactivé | un appui ou un relâchement perdu est renvoyé |
| Keyboard for the PS5 | désactivé | le clavier de la Vita s'ouvre quand la PS5 attend du texte |
| Spaced decoder calls | désactivé | laisse souffler le décodeur entre deux images |
| Long decode queue, Two-step decoder, Heartbeat reply, Smooth catch-up, Faster input, Lower bitrate after a loss | activé | ce qui rend le jeu fluide et rapide : laissez-les activés |

## Jouer loin de chez soi

Pour une console déjà appairée à la maison. Par PlayStation, une PS5 seulement.

**Avant de partir**

1. Sur la PS5 : le mode repos avec *Rester connecté à Internet* et *Activer la mise sous tension de la PS5 depuis le
   réseau*, comme au [premier lancement](#premier-lancement). Ne l'éteignez pas complètement.
2. Sur la Vita, *Settings > Account > PlayStation Network* : scannez le code avec l'appareil photo d'un téléphone,
   pas avec la PS App, connectez-vous dans son navigateur, copiez
   toute l'adresse de la page d'arrivée, puis ✕ pour la coller. *Play over the Internet* s'active tout seul.
3. Si vous pouvez, ouvrez les ports de votre box, comme plus bas : la connexion prend alors quelques secondes au lieu d'une
   minute au plus, et marche sur plus de réseaux.

**Sur place**, appuyez sur *Connect*, comme à la maison.

![Loin de chez soi](screenshots/away.png)

**Les deux chemins.** *Par PlayStation*, la Vita et la PS5 cherchent un passage entre elles ; certains réseaux ne le
permettent pas, et VitaPlay dit alors *This Wi-Fi blocks the way to your PS5*. Un partage de connexion marche souvent. Le
*lien direct* va tout droit à votre box : il lui faut les ports de la lecture à distance ouverts **à la maison**.

| Protocole | Ports | Vers |
|---|---|---|
| TCP | 9295 | l'adresse locale de la PS5 |
| UDP | 9296, 9297, 9302, 9303 | l'adresse locale de la PS5 |

- Donnez d'abord à la PS5 une adresse locale fixe dans la box, sinon les règles ne viseront plus rien après un
  redémarrage.
- Une PS5 a deux adresses, l'une par câble et l'autre en Wi-Fi : prenez celle par laquelle elle est vraiment connectée.
- VitaPlay apprend l'adresse de chez vous à la première connexion par PlayStation. Si vous la connaissez, ou si elle a un
  nom, saisissez-la dans *Options > Direct address*. Beaucoup de box changent d'adresse après un redémarrage : la connexion
  suivante par PlayStation apprend la nouvelle.
- Pour une PS4 : UDP 987, 9296 et 9297, TCP 9295, et son adresse saisie à la main.
- Ces règles laissent Internet atteindre le service de lecture à distance de la console, qui ne lance un jeu
  que pour un appareil appairé. Retirez-les quand vous n'en avez plus besoin.

## Quand ça ne va pas

| Ce que vous voyez | Quoi faire |
|---|---|
| La console n'est pas trouvée | même réseau, PS5 allumée ou en mode repos, lecture à distance activée ; sinon *Enter an IP address* |
| Appairage refusé, CE-110032-7 | la Vita et la PS5 n'ont pas le même compte PSN ; *Settings > Account > Read account ID again* |
| L'image se fige, le son s'arrête, les boutons ne répondent plus | approchez-vous de la box : sous 50 % de signal (*Settings > Account > Wi-Fi*), les gels sont fréquents. Profil *Weak Wi-Fi*. Bluetooth coupé, économie d'énergie du Wi-Fi désactivée dans les paramètres de la Vita |
| L'image s'est dégradée avec le temps | menu en jeu, *Restore full quality* |
| L'image est en retard | profil *Lowest latency*, et *Measure delay* pour savoir quel côté est lent |
| De petits carrés dans les scènes sombres | un débit plus haut si le Wi-Fi le permet |
| Repartir de zéro | supprimez `ux0:data/VitaPlay/chiaki.toml` (il faudra appairer de nouveau) |

VitaPlay n'est pas VitaRPS5 : merci de ne pas signaler ses problèmes à l'auteur de VitaRPS5.

## Mesurer et comparer

Pour savoir si un réglage change quelque chose, jouez trois fois **dix minutes au même endroit du même jeu** : sans,
avec, puis sans. Le plus simple : *Settings > Advanced > Test options > Automatic test* le fait pour vous et montre le
résultat. À la main, changez un seul réglage à la fois, depuis le menu en jeu ou *Settings > Advanced*, sans fermer
VitaPlay : un seul journal contient alors tout le test.

Pour récupérer les journaux, *Settings > Advanced > Send logs to a phone* : scannez le code avec un téléphone du même
Wi-Fi, touchez un journal, il est enregistré. La page n'existe que tant que la Vita la montre.

![Envoyer les journaux](screenshots/logs.png)

Ils sont aussi dans `ux0:data/VitaPlay/logs`, par le FTP de VitaShell (Select) ou par câble USB.

## Les fichiers sur la Vita

| Dans `ux0:data/VitaPlay/` | |
|---|---|
| `chiaki.toml` | les réglages, les consoles appairées, l'adresse de chez vous et la connexion PSN : **ne le partagez jamais** |
| `sessions.txt` | l'historique des parties |
| `network.txt` | la taille des paquets sur les connexions déjà mesurées, sans nom ni adresse |
| `logs/` | un journal par lancement ; les adresses Internet publiques sont masquées |
