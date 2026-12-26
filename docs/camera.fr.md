# Caméra

Joue avec ton chat depuis une autre pièce : tourne une caméra IP vers le coin de jeu, et l'écran principal du robot affiche son image derrière le joystick. La caméra est facultative, et rien n'est enregistré.

## Ce qu'il te faut

| Quoi | Remarques |
|------|-------|
| Une caméra IP sur ton Wi-Fi | Elle doit donner un flux **MJPEG** ou un instantané **JPEG** à une adresse `http://`, ou du **H.264** à une adresse `rtsp://` (la plupart des caméras de marque ; [expérimental](#caméras-rtsp)). Un vieux téléphone Android ou un ESP32-CAM conviennent aussi. |
| Son adresse | Voir [Trouver l'adresse de la caméra](#trouver-ladresse-de-la-caméra). |
| Un robot avec PSRAM, pour une caméra `rtsp://`, une caméra qui demande un mot de passe, ou pour la voir loin de chez toi | Une ESP32-S3 **N16R8** ou **N8R8** : voir [Quelle carte ?](bom.fr.md#quelle-carte-). |

Le robot n'a pas de support de caméra : pose-la sur une étagère ou un mur à côté.

## La configurer

### Laisse le robot chercher

Le robot peut chercher sur ton réseau les caméras qui parlent **ONVIF**, un standard des caméras IP.

> **Expérimental.** La recherche n'a été testée qu'avec des caméras simulées : nous n'avions pas de vraie caméra ONVIF. Elle peut ne pas trouver la tienne, ou ne pas savoir la lire. Dans ce cas, configure-la [à la main](#à-la-main) et [dis-le-nous](#la-recherche-ne-trouve-pas-ou-ne-lit-pas-ta-caméra) : c'est ton rapport qui nous permet de corriger.

1. Dans l'application de la caméra, active l'ONVIF s'il y a un réglage pour ça. Certaines caméras demandent un compte ONVIF à part, créé au même endroit.
2. Sur la page du robot, ouvre **Réglages → Matériel → Caméra** et touche **Rechercher des caméras**. Ça prend environ 4 secondes.
3. Touche ta caméra, saisis son identifiant et touche **Voir ses flux**.
4. Touche un flux. Le robot en recommande un petit, car l'image passe par son Wi-Fi.
5. L'adresse est remplie : touche **Enregistrer**, puis reviens à l'écran principal.

<details markdown="1">
<summary>Ce que tu peux choisir, et pourquoi certains flux sont grisés</summary>

- **Les flux RTSP** demandent un ESP32-S3 avec PSRAM. Sans PSRAM, seul un instantané qui ne demande pas d'identifiant convient.
- **Les flux H.265 sont inutilisables.** Dans l'application de la caméra, choisis H.264 pour ce flux, ou prends le flux secondaire.
- **Ta caméra n'est pas dans la liste ?** Tape son adresse IP (dans son application ou ta box) et touche **Interroger cette adresse**. Ajoute le port si tu le connais, comme `192.168.1.50:8000`.
- **L'identifiant** n'est envoyé qu'à la caméra que tu as choisie, et n'est enregistré que quand tu touches **Enregistrer**.
- Le robot ne cherche que sur ton réseau, jamais par l'accès à distance, et seulement quand tu le demandes.

</details>

### À la main

1. Ouvre l'adresse de la caméra dans le navigateur de ton téléphone : elle doit afficher l'image. (Pas pour `rtsp://`, que les navigateurs ne savent pas ouvrir : essaie-la dans [VLC](https://www.videolan.org/), **Ouvrir un flux réseau**.)
2. Sur la page du robot, ouvre **Réglages → Matériel → Caméra**.
3. Colle l'adresse dans **Adresse de la caméra** et choisis le **Type d'image** : **Flux vidéo (MJPEG ou RTSP)** ou **Instantané (JPEG, chaque seconde)**.
4. Si la caméra demande un identifiant, saisis son nom d'utilisateur et son mot de passe.
5. Touche **Enregistrer**, puis reviens à l'écran principal : l'image est derrière le joystick.

<details markdown="1">
<summary>Changer ou retirer la caméra plus tard</summary>

- **Nouveau chemin ou type d'image :** laisse les champs de l'identifiant vides, le robot garde celui enregistré.
- **Autre caméra** (autre adresse IP, autre nom ou autre port) : saisis son identifiant. Le robot n'envoie jamais celui d'une caméra à une autre.
- **Oublier l'identifiant de la caméra** efface l'identifiant, **Retirer la caméra** efface tout.

</details>

## Sur l'écran principal

- **Fais glisser le joystick sur l'image**, comme d'habitude. **Joystick seul** masque l'image et **Afficher la caméra** la ramène ; chaque téléphone retient son choix.
- **Téléphone à l'horizontale :** l'image remplit l'écran, avec le joystick et **Ranger** par-dessus. Le bouton de rotation dans le coin de l'image le fait pour toi (sur un iPhone, il te rappelle de tourner le téléphone).
- **Sur un ordinateur**, dans une fenêtre large, l'image prend l'essentiel de l'écran et les commandes sont dans une colonne à droite.

## Via le robot ou directement depuis la caméra

Sur une carte avec PSRAM, **Afficher l'image via le robot** est coché par défaut : le robot va chercher l'image et la transmet à ton téléphone. Ainsi :

- **L'identifiant de la caméra reste sur le robot** : ton téléphone ne le voit jamais.
- **Ça marche loin de chez toi**, avec l'[accès à distance](remote-access.fr.md).
- **Deux téléphones à la fois** peuvent afficher l'image.

Ton téléphone charge l'image directement depuis la caméra, à la maison seulement et sans identifiant, quand la carte n'a pas de PSRAM, quand l'adresse commence par `https://` ou quand tu décoches la case. Une caméra `rtsp://` passe toujours par le robot.

<details markdown="1">
<summary>Vie privée : qui voit quoi</summary>

- Rien n'est enregistré et il n'y a pas de son. Le robot ne se connecte à la caméra que pendant qu'une page affiche l'image.
- Toute personne qui peut ouvrir la page du robot peut voir l'image et lire l'adresse de la caméra, mais jamais son identifiant. Il n'est jamais non plus dans le log ni dans le rapport de diagnostic.
- Quelques caméras veulent le mot de passe dans le chemin de l'adresse (`…user=admin&password=…`) : toute personne qui ouvre la page peut alors le lire. Donne à la caméra un mot de passe rien qu'à elle.
- Un [code PIN des réglages](features.fr.md#sécurité) empêche tes invités de changer la caméra.

</details>

## Trouver l'adresse de la caméra

Cherche sur le web le modèle de ta caméra avec « MJPEG URL » ou « snapshot URL », ou regarde dans son application ou sa page web. Quelques adresses courantes :

| Caméra | Flux (MJPEG) | Instantané (JPEG) |
|---|---|---|
| Téléphone Android avec l'application *IP Webcam* | `http://<ip-du-téléphone>:8080/video` | `http://<ip-du-téléphone>:8080/shot.jpg` |
| ESP32-CAM (exemple CameraWebServer) | `http://<ip-de-la-caméra>:81/stream` | `http://<ip-de-la-caméra>/capture` |
| En passant par go2rtc | `http://<ip-de-go2rtc>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` | `http://<ip-de-go2rtc>:1984/api/frame.jpeg?src=cat_cam_mjpeg` |

Pour une adresse `rtsp://`, cherche « RTSP URL » : voir [Caméras RTSP](#caméras-rtsp).

Utilise l'adresse IP de la caméra et donne-lui une adresse fixe dans ta box (une *réservation DHCP*), pour qu'elle ne change pas. Une adresse `https://` ne marche que si ton téléphone fait confiance au certificat de la caméra.

## Caméras RTSP

> [!WARNING]
> Le RTSP est **expérimental** : il n'a été essayé qu'avec des serveurs de test, jamais avec une vraie caméra. La tienne marchera peut-être, ou pas. Dans les deux cas, [dis-le-nous](#dis-nous-si-ça-marche) : c'est comme ça qu'on l'améliore.

Sur un [ESP32-S3 avec PSRAM](bom.fr.md#quelle-carte-), le robot ouvre le flux RTSP de la caméra et transmet sa vidéo telle quelle à ton téléphone, sans la convertir. C'est donc la caméra qui décide de ce qui marche :

- **Du H.264, pas du H.265.** La plupart des navigateurs ne savent pas afficher le H.265 (aussi appelé HEVC, ou encodage « smart » ou « + »). Choisis H.264 dans l'appli de la caméra.
- **Le deuxième flux est souvent le meilleur choix.** Les caméras ont en général un flux principal (grand) et un deuxième, appelé secondaire, sub ou basse qualité. Il démarre plus vite, supporte un Wi-Fi plus faible, et il est souvent en H.264 quand le principal ne l'est pas.
- **Un navigateur récent.** Sur un iPhone, iOS 17.1 ou plus.

**L'adresse** ressemble à `rtsp://<ip-de-la-caméra>:554/<chemin>` ; le chemin est dans la notice de la caméra, ou cherche son modèle sur le web avec « RTSP URL ». Sur beaucoup de caméras, il faut d'abord activer le RTSP (ou l'ONVIF) dans leur appli, parfois avec un nom d'utilisateur et un mot de passe à part.

Pas de son, et pas de commande de la caméra elle-même.

### Dis-nous si ça marche

Que l'image s'affiche ou non, dis-le-nous : ouvre la page **Infos** du robot après une minute d'essai, et envoie le **rapport de diagnostic** avec la **marque et le modèle** de ta caméra ([Obtenir de l'aide](../SUPPORT.fr.md)). Le rapport dit jusqu'où le robot est allé avec la caméra, jamais son adresse ni son identifiant.

### Autre solution : go2rtc

Pour une caméra en H.265, un robot sans PSRAM, ou si le robot n'arrive pas à afficher la tienne, [go2rtc](https://github.com/AlexxIT/go2rtc), gratuit, transforme le RTSP en flux MJPEG. Il tourne sur un ordinateur toujours allumé, comme un serveur Home Assistant, un Raspberry Pi ou un NAS. Le mot de passe de la caméra reste dans go2rtc.

<details markdown="1">
<summary>Configurer go2rtc</summary>

1. Installe go2rtc : sur Home Assistant OS, ajoute l'application go2rtc depuis le [dépôt d'applications d'AlexxIT](https://github.com/AlexxIT/hassio-addons) ; ailleurs, utilise son image Docker ou son exécutable (voir son README).
2. Dans son fichier `go2rtc.yaml`, ajoute ta caméra, et un second flux qui la convertit en MJPEG :

    ```yaml
    streams:
      cat_cam: rtsp://utilisateur:motdepasse@192.168.1.50:554/stream1
      cat_cam_mjpeg: ffmpeg:cat_cam#video=mjpeg
    ```

    L'adresse RTSP et son chemin (`/stream1` ici) sont dans la notice de ta caméra.
3. Ouvre la page de go2rtc, `http://<ip-de-go2rtc>:1984/`, et vérifie que `cat_cam_mjpeg` s'affiche.
4. Dans les réglages du robot, utilise `http://<ip-de-go2rtc>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` comme **Flux vidéo (MJPEG ou RTSP)**.

La page de go2rtc est ouverte à tout ton réseau par défaut ; consulte son README pour la protéger.

</details>

## Où placer la caméra

- **Tournée vers le coin de jeu**, assez large pour voir toute la portée de la baguette.
- **Hors de portée du chat**, câble caché.
- **Pas face à une fenêtre**, sinon le chat apparaît comme une ombre.
- **Près de ton Wi-Fi.**

## Dans Home Assistant

Le robot n'envoie pas sa caméra à Home Assistant : ajoute-la là-bas avec sa propre intégration, puis choisis-la dans la carte caméra du tableau de bord tout prêt. Voir [Ajouter ta caméra](home-assistant.fr.md#ajouter-ta-caméra-facultatif).

## La recherche ne trouve pas ou ne lit pas ta caméra

La recherche est expérimentale, et chaque marque a sa façon de parler ONVIF. Pour nous aider à prendre la tienne en charge :

1. Relance la recherche, pour que le log du robot contienne ce qui s'est passé.
2. Ouvre **Réglages → Infos** et touche **Copier le rapport**. La recherche n'y écrit ni adresse, ni nom, ni identifiant.
3. Envoie-le avec la **marque et le modèle** de ta caméra : [ouvre une issue](https://github.com/vistorx/CatWandConnect/issues/new/choose) ou poste-le sur [Discord](https://discord.gg/Rbqge3v9dk) (voir [Obtenir de l'aide](../SUPPORT.fr.md)).

Si ça marche, dis-nous aussi la marque et le modèle. En attendant, configure la caméra [à la main](#à-la-main).

## Dépannage

| Problème | Que faire |
|---------|---------------|
| **Rechercher des caméras** ne trouve rien | Vérifie que la caméra est sur le même réseau Wi-Fi (pas un réseau invité) et que l'ONVIF est activé dans son application, puis tape son adresse IP et touche **Interroger cette adresse**. Toujours rien : configure-la [à la main](#à-la-main). |
| La caméra refuse l'identifiant pendant la recherche | Utilise son compte ONVIF si son application en a un. Beaucoup de caméras bloquent les connexions quelques minutes après plusieurs erreurs. |
| *L'image de la caméra ne se charge pas* | Ouvre l'adresse dans le navigateur du même téléphone. Pas d'image non plus : l'adresse est fausse ou la caméra est éteinte. Loin de chez toi : il faut que [le robot relaie l'image](#via-le-robot-ou-directement-depuis-la-caméra). |
| *La caméra refuse l'identifiant du robot* | Saisis de nouveau le nom d'utilisateur et le mot de passe dans Réglages → Matériel → Caméra. Pour ne pas bloquer ton compte sur la caméra, le robot ne retente pas un identifiant refusé avant 30 minutes, ou avant que tu l'enregistres de nouveau. |
| *Le robot n'arrive pas à joindre la caméra* | Vérifie que la caméra est allumée et que son adresse et son port sont justes. La page continue d'essayer toute seule. |
| *La réponse de la caméra n'est pas une image* | L'adresse donne une page web, ou son chemin est faux : vérifie-le (par exemple `/stream` ou `/capture`) et le type d'image. |
| *Cette caméra envoie du H.265* | Choisis H.264 dans l'appli de la caméra, ou utilise l'adresse de son deuxième flux. Voir [Caméras RTSP](#caméras-rtsp). |
| *La caméra répond mais sa vidéo n'arrive pas*, ou *ses images sont trop grandes* | Utilise l'adresse de son deuxième flux. Puis [dis-le-nous](#dis-nous-si-ça-marche). |
| *Ce navigateur ne sait pas afficher la vidéo de la caméra* | Mets-le à jour, ou utilise un Chrome, un Safari (iOS 17.1 ou plus) ou un Firefox récent. |
| *Touche la page pour lancer l'image* | Un iPhone en économie d'énergie ne lance pas les vidéos tout seul : touche une fois. |
| Une image RTSP se fige, puis saute | Des paquets se perdent ou ton téléphone ne suit pas : utilise le deuxième flux, ou rapproche la caméra et le robot de ton Wi-Fi. |
| *Trop de téléphones affichent la caméra* | Touche **Joystick seul** sur un autre téléphone. |
| L'image s'affiche sur un téléphone mais pas sur un autre | Sans le relais, beaucoup de caméras bon marché ne servent qu'un téléphone à la fois : ferme la page sur l'autre, ou passe par [go2rtc](#autre-solution--go2rtc). |
| L'image ne bouge jamais | L'adresse donne un instantané : choisis **Instantané (JPEG, chaque seconde)**. |
| Un instantané affiche parfois une erreur | La caméra met du temps à répondre : utilise son flux MJPEG si elle en a un. |
| Les réglages refusent l'adresse ou l'identifiant | Une adresse `rtsp://` demande un ESP32-S3 avec PSRAM ; sinon, vois [go2rtc](#autre-solution--go2rtc). Un identifiant demande une carte avec PSRAM, avec une adresse `http://` ou `rtsp://`. |
