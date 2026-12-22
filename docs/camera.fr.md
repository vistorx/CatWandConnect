# Caméra

Joue avec ton chat depuis une autre pièce : avec une caméra IP tournée vers le coin de jeu, l'écran principal du robot affiche l'image de la caméra avec le joystick par-dessus. Tu vois le chat, la baguette et où elle va, et tu fais glisser le joystick sur l'image.

La caméra est facultative et c'est la tienne : toute caméra qui donne un flux MJPEG ou un instantané JPEG en http fonctionne, avec ou sans identifiant (un nom d'utilisateur et un mot de passe), et les caméras qui ne donnent que du RTSP fonctionnent en passant par [go2rtc](https://github.com/AlexxIT/go2rtc), gratuit. Le robot n'a pas de support de caméra : pose la caméra sur une étagère ou un mur à côté.

!!! note "Vie privée"
    Sur un robot avec PSRAM, le robot va chercher l'image sur la caméra et la transmet à ton téléphone ([via le robot](#via-le-robot-ou-directement-depuis-la-caméra)) ; sur les autres cartes, ton téléphone la charge directement depuis la caméra. Dans les deux cas, rien n'est enregistré et il n'y a pas de son. Le robot ne se connecte à la caméra que pendant qu'une page affiche l'image, sur ton réseau à la maison, et garde l'identifiant de la caméra pour lui : il ne l'affiche plus jamais, ne l'écrit jamais dans son log et le laisse hors du rapport de diagnostic. Toute personne qui peut ouvrir la page du robot peut voir la caméra et lire son adresse (jamais son identifiant) : mets un [code PIN des réglages](features.fr.md#sécurité) pour que tes invités ne puissent pas la changer, et ne tourne pas la caméra vers un endroit où l'on veut être tranquille.

## Ce qu'il te faut

| Quoi | Remarques |
|------|-------|
| Une caméra IP sur ton Wi-Fi | Une caméra qui donne un flux **MJPEG** ou un instantané **JPEG** à une adresse `http://`, avec ou sans identifiant. Pour une caméra qui ne donne que du **RTSP** (la plupart des caméras de marque récentes), ajoute go2rtc ([plus bas](#caméras-rtsp)). Un vieux téléphone Android avec une application de caméra IP, ou un ESP32-CAM, conviennent aussi. |
| Pour une caméra avec identifiant, ou pour la voir loin de chez toi | Un robot avec PSRAM (ESP32-S3 **N16R8** ou **N8R8**, voir [Quelle carte ?](bom.fr.md#quelle-carte-)) : il relaie l'image. Sur les autres cartes, utilise une adresse de caméra sans identifiant, ou go2rtc. |
| Son adresse | Dans sa notice, son application ou sa page web : voir [Trouver l'adresse de la caméra](#trouver-ladresse-de-la-caméra). |

## La configurer

1. Vérifie d'abord l'adresse dans le navigateur de ton téléphone : elle doit afficher l'image de la caméra (une image qui bouge pour un flux).
2. Sur la page du robot, ouvre **Réglages → Matériel → Caméra**.
3. Colle l'adresse dans **Adresse de la caméra**, et choisis le **Type d'image** : **Flux vidéo (MJPEG)** pour un flux, **Instantané (JPEG, chaque seconde)** pour une image fixe que la page recharge chaque seconde.
4. Si la caméra demande un identifiant, tape son **Nom d'utilisateur de la caméra** et son **Mot de passe de la caméra**. Laisse **Afficher l'image via le robot** coché.
5. Appuie sur **Enregistrer** (tape le code PIN des réglages s'il y en a un).
6. Reviens à l'écran principal : l'image de la caméra est derrière le joystick.

Le robot n'affiche plus jamais le mot de passe : pour changer plus tard le chemin ou le type d'image, laisse les champs de l'identifiant vides et le robot garde celui enregistré. Pour une autre caméra (autre adresse IP, autre nom ou autre port), retape l'identifiant : le robot n'envoie jamais celui d'une caméra à une autre. **Oublier l'identifiant de la caméra** l'efface. Pour ne plus utiliser la caméra, appuie sur **Retirer la caméra** au même endroit ; le robot oublie aussi son identifiant.

## Via le robot ou directement depuis la caméra

Sur un robot avec PSRAM (ESP32-S3 N16R8 ou N8R8), **Afficher l'image via le robot** est coché par défaut : ton téléphone charge l'image depuis le robot, et le robot va la chercher sur la caméra avec l'identifiant enregistré et la transmet au fur et à mesure, sans la garder. Ainsi :

- **L'identifiant reste sur le robot.** Ton téléphone ne le voit jamais, et les navigateurs qui refusent les images avec un mot de passe dans l'adresse l'affichent quand même.
- **Ça marche loin de chez toi.** Avec l'[accès à distance](remote-access.fr.md), ton téléphone joint le robot, et le robot joint la caméra sur ton réseau à la maison.
- **Deux téléphones à la fois.** Le robot relaie l'image vers deux téléphones en même temps ; un troisième affiche « Trop de téléphones affichent la caméra ».

Le robot ne se connecte à la caméra que pendant qu'une page affiche l'image, et ferme la connexion dès que la page se ferme ou passe en **Joystick seul**. Il ne relaie que les adresses `http://` : avec une caméra en `https://`, avec la case décochée, ou sur une carte sans PSRAM, ton téléphone charge l'image directement depuis la caméra, comme avant, et seulement à la maison.

## Sur l'écran principal

- **Le joystick sur l'image.** Le joystick devient transparent sur l'image de la caméra et fonctionne comme d'habitude : fais glisser, la baguette suit ; relâche, elle s'arrête. Le curseur de vitesse, la session de jeu et Ranger restent en dessous.
- **Joystick seul.** Le bouton dans le coin de l'image passe au joystick seul, et revient avec **Afficher la caméra**. Chaque téléphone retient son choix. Avec le joystick seul, la page arrête de charger l'image.
- **Sur un ordinateur.** Dans une fenêtre large, l'image prend l'essentiel de l'écran, le joystick est dans son coin en bas à droite, et les positions, la vitesse, la session de jeu et **Ranger** restent dans une colonne à droite.
- **Téléphone tenu à l'horizontale.** L'image remplit l'écran, le joystick est à droite et **Ranger** en bas à gauche. Remets le téléphone droit pour la session de jeu et le curseur de vitesse. Sur un téléphone, le bouton de rotation en haut à droite de l'image le fait pour toi : il passe en plein écran à l'horizontale, puis revient à la verticale. Là où le navigateur ne peut pas tourner la vue (iPhone), il te rappelle de tourner le téléphone.
- **Loin de chez toi.** Avec l'[accès à distance](remote-access.fr.md), l'image s'affiche quand le robot la relaie ([via le robot](#via-le-robot-ou-directement-depuis-la-caméra)). Quand ton téléphone la charge directement depuis la caméra, il ne peut pas joindre la caméra depuis l'extérieur : appuie sur **Joystick seul**.

## Trouver l'adresse de la caméra

Cherche sur le web le modèle de ta caméra avec « MJPEG URL » ou « snapshot URL », ou regarde dans son application ou sa page web. Quelques adresses courantes :

| Caméra | Flux (MJPEG) | Instantané (JPEG) |
|---|---|---|
| Téléphone Android avec l'application *IP Webcam* | `http://<ip-du-téléphone>:8080/video` | `http://<ip-du-téléphone>:8080/shot.jpg` |
| ESP32-CAM (exemple CameraWebServer) | `http://<ip-de-la-caméra>:81/stream` | `http://<ip-de-la-caméra>/capture` |
| En passant par go2rtc | `http://<ip-de-go2rtc>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` | `http://<ip-de-go2rtc>:1984/api/frame.jpeg?src=cat_cam_mjpeg` |

Utilise l'adresse IP de la caméra et donne-lui une adresse fixe dans ta box (une *réservation DHCP*), pour qu'elle ne change pas. Une adresse `https://` ne fonctionne que si la caméra a un certificat auquel ton téléphone fait confiance.

## Caméras RTSP

Les navigateurs ne savent pas lire le RTSP, et le robot ne le relaie pas. Mets [go2rtc](https://github.com/AlexxIT/go2rtc) entre les deux : il est gratuit, tourne sur un ordinateur toujours allumé (un serveur Home Assistant en tant qu'application, un Raspberry Pi, un NAS avec Docker), se connecte à la caméra avec son mot de passe, et donne à tes téléphones un flux MJPEG sans mot de passe. Sur un robot sans PSRAM, go2rtc est aussi la solution pour une caméra qui demande un identifiant : la plupart des navigateurs refusent une image dont l'adresse contient un nom d'utilisateur et un mot de passe (`http://utilisateur:motdepasse@…`), Chrome et Edge par exemple.

1. Installe go2rtc : sur Home Assistant OS, ajoute l'application go2rtc depuis le [dépôt d'applications d'AlexxIT](https://github.com/AlexxIT/hassio-addons) ; ailleurs, utilise son image Docker ou son exécutable (voir son README).
2. Dans son fichier `go2rtc.yaml`, ajoute ta caméra, et un second flux qui la convertit en MJPEG :

    ```yaml
    streams:
      cat_cam: rtsp://utilisateur:motdepasse@192.168.1.50:554/stream1
      cat_cam_mjpeg: ffmpeg:cat_cam#video=mjpeg
    ```

    L'adresse RTSP et son chemin (`/stream1` ici) sont dans la notice de ta caméra.
3. Ouvre la page de go2rtc, `http://<ip-de-go2rtc>:1984/`, et vérifie que `cat_cam_mjpeg` s'affiche.
4. Dans les réglages du robot, utilise `http://<ip-de-go2rtc>:1984/api/stream.mjpeg?src=cat_cam_mjpeg` comme **Flux vidéo (MJPEG)**.

Le mot de passe de la caméra reste alors dans go2rtc. La page de go2rtc est ouverte à tout ton réseau par défaut ; vois son README pour la protéger.

## Où placer la caméra

- **Fixe, tournée vers le coin de jeu**, assez large pour voir toute la portée de la baguette et le chat autour.
- **Hors de portée du chat** : sur une étagère haute ou un mur, câble caché, pour qu'elle ne soit ni renversée ni mâchouillée.
- **Pas face à une fenêtre**, sinon le chat apparaît comme une ombre à contre-jour.
- **Près de ton Wi-Fi** : un flux a besoin d'un signal stable.

## Dans Home Assistant

Home Assistant affiche la caméra avec sa propre intégration (la marque de la caméra, MJPEG IP Camera ou Generic camera), pas en passant par le robot : le robot n'envoie pas l'adresse de la caméra à Home Assistant. Les tableaux de bord tout prêts ont une carte caméra à faire pointer dessus : voir [Ajouter ta caméra](home-assistant.fr.md#ajouter-ta-caméra-facultatif).

## Dépannage

| Problème | Ce qu'il faut vérifier |
|---------|---------------|
| *L'image de la caméra ne se charge pas* | Ouvre l'adresse dans le navigateur du même téléphone. Si elle ne s'affiche pas là non plus, l'adresse, l'IP de la caméra ou son port est faux, ou la caméra est éteinte. Si elle s'affiche là mais pas sur la page du robot, vois les lignes suivantes. |
| *La caméra refuse l'identifiant du robot* | Le nom d'utilisateur ou le mot de passe enregistré pour la caméra est faux : retape-les dans Réglages → Matériel → Caméra et enregistre. |
| *Le robot n'arrive pas à joindre la caméra* | La caméra est éteinte, ou son adresse ou son port est faux. Le robot abandonne au bout de 3 secondes ; la page réessaie quand tu la recharges. |
| *La réponse de la caméra n'est pas une image* | L'adresse donne une page web, pas l'image : vérifie son chemin (par exemple `/stream` ou `/capture`) et le type d'image. |
| *Trop de téléphones affichent la caméra* | Le robot relaie l'image vers deux téléphones à la fois : ferme-la sur un autre téléphone (ou appuie sur **Joystick seul** dessus). |
| L'adresse contient `utilisateur:motdepasse@` | Les réglages déplacent le nom d'utilisateur et le mot de passe dans leurs propres champs, et le robot les garde. Sur un robot sans PSRAM, un identifiant n'est pas possible : passe par [go2rtc](#caméras-rtsp), ou utilise une adresse de la caméra sans mot de passe. |
| Adresse RTSP (`rtsp://…`) | Les réglages la refusent : les navigateurs ne savent pas lire le RTSP. Passe par [go2rtc](#caméras-rtsp). |
| Une image fixe qui ne bouge jamais | L'adresse donne un instantané : choisis **Instantané (JPEG, chaque seconde)** comme type d'image. |
| L'*instantané* clignote ou affiche une erreur de temps en temps | La caméra met du temps à répondre : utilise plutôt son flux MJPEG si elle en a un. |
| L'image s'affiche sur un téléphone et pas sur un autre | La caméra ne sert qu'un flux à la fois (beaucoup de caméras bon marché font ça) : ferme la page sur l'autre téléphone, ou passe par go2rtc, qui partage un seul flux avec tous les téléphones. |
| Adresse `https://` | Le robot ne relaie pas le https, et le téléphone peut ne pas faire confiance au certificat de la caméra : utilise son adresse `http://`. |
| Loin de chez toi | L'image ne s'affiche que quand le robot la relaie : un robot avec PSRAM, une adresse `http://` et **Afficher l'image via le robot** coché. |
