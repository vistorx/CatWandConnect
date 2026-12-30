# API du robot

L'API HTTP et WebSocket du robot, servie sur le port 80 à `http://<device-name>.local/`. L'interface du robot n'utilise que cette API, et elle est ouverte aux tiers : scripts, tableaux de bord et l'intégration native pour Home Assistant.

Chaque commande passe par le Robot core : les limites de course, les limites de vitesse et les priorités s'appliquent quelle que soit la source.

Les angles sont en degrés, tels qu'envoyés aux servos (0–180).

## Version de l'API

La version actuelle de l'API est **1**. `GET /api/info` la renvoie dans `api`, et le robot l'annonce sur le réseau (voir [Découverte](#découverte-mdns)), pour qu'une intégration puisse la vérifier avant d'utiliser le robot.

La version de l'API n'augmente que quand un changement casserait une intégration existante : une route ou un champ supprimé ou renommé, un sens ou une unité qui change. Les ajouts (une nouvelle route, un nouveau champ, une nouvelle valeur) la gardent ; les clients ignorent les champs qu'ils ne connaissent pas.

| Version de l'API | Premier firmware | Ce qu'elle contient |
|------------------|------------------|---------------------|
| 1 | 0.2.0-beta.2 | Tout ce qui est sur cette page. Un robot dont `/api/info` n'a pas de champ `api` est plus ancien. |

Ajouts depuis, sans nouvelle version de l'API :

| Firmware | Ajouts |
|----------|--------|
| 0.2.0-beta.4 | `channel` et `chipFamily` dans `/api/info`, `channel` dans les réglages, `POST /api/update/available`. |
| 0.3.0-beta.1 | `GET /api/journal`, `POST /api/time`, les messages WebSocket `journal` et `hello`, `sessionsToday` dans `state`, l'en-tête `X-CatWandConnect-Client`, le topic d'événement de session de jeu, `/api/remote-access`. |
| 0.3.0-beta.2 | `/api/camera`. |
| 0.3.0-beta.3 | `GET /api/camera/stream` et l'identifiant de la caméra ; NetBird, WireGuard et Headscale dans `/api/remote-access` ; `/api/schedule`, `schedule` dans `state`, `offsets` dans `POST /api/time` et les topics MQTT de la programmation ; `stopButtonPin` dans `/api/hardware` et la source `stop_button` du journal. |
| Pas encore publié | Les adresses `rtsp://` dans `/api/camera`, `video/mp4` et de nouvelles erreurs pour `GET /api/camera/stream` ; `/api/camera/search` et `/api/camera/search/read`. |

## Découverte (mDNS)

Une fois sur le Wi-Fi, le robot répond à `<hostname>.local` et annonce deux services sur le port 80 :

- `_http._tcp`, pour les navigateurs et les outils réseau ;
- `_catwandconnect._tcp`, que cherche l'intégration native (le zeroconf de Home Assistant), avec ces enregistrements TXT :

| Clé | Valeur | Exemple |
|-----|--------|---------|
| `id` | Identifiant d'appareil : 8 chiffres hexadécimaux, tirés une fois et gardés en flash. Il ne change ni au renommage, ni avec l'adresse IP, ni avec les mises à jour ; sers-t'en pour distinguer les robots. | `3f9a12c4` |
| `api` | Version de l'API. | `1` |
| `version` | Version du firmware. | `0.2.0` |
| `name` | Le nom du robot, tel que le propriétaire l'a saisi (UTF-8). | `CatWandConnect` |

Les enregistrements sont fixés au démarrage ; renommer le robot le redémarre, donc `name` suit.

## Code PIN des réglages

Le propriétaire peut définir un code PIN facultatif (désactivé par défaut). Tant qu'il est actif, les requêtes marquées 🔒 ci-dessous répondent `401 {"error":"pin_required"}` sauf si elles portent un jeton de session dans un en-tête `Authorization: Bearer <token>`. Le pilotage manuel (y compris `/api/position`), le rangement, le curseur de vitesse (`playSpeed`), la session de jeu (`/api/play` et `sessionMinutes`), l'horloge du robot (`/api/time`) et tous les `GET` sauf `/api/camera/search` n'en ont jamais besoin.

| Requête | Réponse |
|---------|---------|
| `GET /api/auth` | `{"enabled":true,"authorized":false,"lockedFor":0}`. `authorized` indique si le jeton envoyé, s'il y en a un, est valide. |
| `POST /api/auth/unlock` avec `{"pin":"2468"}` | `200 {"token":"…"}`. Un code faux renvoie `401 {"error":"wrong_pin"}`. Après 5 codes faux, le déverrouillage est refusé pendant 30 s, durée doublée à chaque nouvel échec jusqu'à 15 min : `429 {"error":"locked_out","retryAfter":30}`. |
| 🔒 `PUT /api/auth/pin` avec `{"pin":"2468"}` | Définit ou change le code (4 à 8 chiffres) et renvoie `{"enabled":true,"token":"…"}`, un nouveau jeton pour l'appelant. `{"pin":""}` le supprime. Un code invalide renvoie `400 invalid_pin`. |

Les jetons vivent dans la mémoire du robot. Ils expirent après 12 h sans utilisation, quand le code change, ou quand le robot redémarre. Un code oublié ne peut être effacé qu'en effaçant et reflashant le robot. En HTTP simple, le code et les jetons ne sont pas chiffrés : le code empêche les invités de modifier la configuration, mais ne protège pas contre quelqu'un qui espionne ton Wi-Fi.

## WebSocket : `/ws`

Messages texte JSON, un par trame, chacun avec un type dans `t`.

### Client → robot

| Message | Effet |
|---------|-------|
| `{"t":"move","h":0.5,"v":-1}` | Pilotage manuel. `h` et `v` sont les déplacements du joystick dans [-1, 1] pour l'axe horizontal et l'axe vertical, en fraction de la vitesse maximale. Les valeurs hors plage sont plafonnées. |
| `{"t":"stop"}` | Termine le pilotage manuel. La baguette ralentit et s'arrête. |
| `{"t":"stow"}` | Ranger : arrête tout le reste, amène la baguette à la position de repos et y relâche les servos. `move` est ignoré jusqu'à la fin du rangement. |
| `{"t":"hello","client":"home_assistant"}` | Envoyé une fois par l'intégration native après la connexion, pour que le journal des sessions de jeu attribue les commandes de cette connexion à Home Assistant. Tout autre client compte comme l'interface du robot. |

**Règle de l'homme mort :** pendant un mouvement, renvoie `move` au moins toutes les 500 ms ; l'interface l'envoie toutes les 100 ms. Si aucun `move` n'arrive pendant 500 ms, ou si un client se déconnecte, le robot s'arrête.

### Robot → client

`state` est envoyé à la connexion d'un client, à chaque changement (au plus toutes les 100 ms), et toutes les 2 s sinon. Un robot qui redémarre ou perd son Wi-Fi ne ferme pas la connexion : après environ 8 s sans message, reconnecte-toi.

```json
{"t":"state","h":92.5,"v":88.0,"activity":"playing","held":true,"playSpeed":0.6,"sessionMinutes":10,"play":{"remaining":587}}
```

| Champ | Signification |
|-------|---------------|
| `h`, `v` | Position actuelle de chaque axe. |
| `activity` | `idle`, `manual`, `stowing`, `calibrating`, `tuning_speed` ou `playing`. |
| `held` | Si les servos sont pilotés. Ils ne sont relâchés qu'une fois la baguette au repos à la position de repos. |
| `playSpeed` | La valeur du curseur de vitesse, pour que toutes les interfaces ouvertes restent synchronisées. |
| `calibrated` | Si la calibration a été faite. |
| `calibration` | L'étape de calibration en cours, `none` hors calibration (voir plus bas). |
| `tuning` | Seulement quand `activity` vaut `tuning_speed` : l'objet du réglage des vitesses (voir plus bas), réglage de l'accélération compris. |
| `sessionMinutes` | La durée de session, en minutes, pour que toutes les interfaces ouvertes restent synchronisées. |
| `play` | Seulement quand `activity` vaut `playing` : `{"remaining": <secondes>}`, le temps restant de la session de jeu, arrondi au-dessus. |
| `name` | Le nom du robot. |
| `sessionsToday` | Les sessions de jeu lancées depuis minuit (heure locale), `null` tant que l'horloge du robot n'est pas réglée (voir [Journal des sessions de jeu](#journal-des-sessions-de-jeu)). |
| `schedule` | `{"enabled": true, "automatic": true, "next": 1792771200}` : les interrupteurs Programmation et Sessions automatiques, et la prochaine session de jeu en secondes depuis 1970 UTC, `null` si elle est inconnue (voir [Programmation](#programmation)). |

`journal` est envoyé à tous les clients quand un événement de session de jeu est enregistré, avec l'événement comme dans [`GET /api/journal`](#journal-des-sessions-de-jeu) :

```json
{"t":"journal","event":{"id":42,"what":"refused","source":"home_assistant_mqtt","reason":"busy","at":1792771200,"ago":0}}
```

## HTTP

### Ranger

`POST /api/stow` (sans corps) fait la même chose que le message WebSocket `stow` et renvoie `202`.

### Position

`POST /api/position` avec `{"axis":"horizontal","degrees":90}` amène un axe à une position et renvoie `202` : c'est le pilotage manuel par position, comme régler une position depuis Home Assistant en MQTT. L'axe y va à la vitesse du pilotage manuel puis s'arrête ; la cible est ramenée dans les limites de course (avant la calibration, dans la plage par défaut 60–120°). Comme tout pilotage manuel, elle termine une session de jeu sans ranger, et elle est ignorée pendant le rangement. `axis` vaut `horizontal` ou `vertical` ; tout autre axe, ou un `degrees` qui n'est pas un nombre, renvoie `400 {"error":"invalid_request"}`. Pas de code PIN.

### Priorités

Au démarrage, le robot commande la position où il s'est arrêté en dernier (ramenée dans les limites de course), puis se range à la vitesse la plus lente, 10 °/s ; `activity` vaut `stowing` pendant ce temps.

Le rangement passe avant toute autre commande et ne peut pas être interrompu. Le pilotage manuel, quelle que soit sa source, annule toute autre activité, y compris une session de jeu. Rien ne reprend tout seul ensuite.

### Session de jeu

La baguette joue toute seule pendant la durée de session, puis se range. Chaque axe tourne en boucle de son côté, jamais au même rythme que l'autre : il va à une position au hasard n'importe où dans ses limites de course, à une vitesse au hasard entre sa vitesse minimale et sa vitesse maximale (`minSpeed`–`maxSpeed`), puis se repose un temps au hasard dans sa plage de pause (`pauseMin`–`pauseMax`), et recommence.

`GET /api/play` renvoie :

```json
{"active":true,"remaining":587,"minutes":10}
```

`active` indique si une session est en cours, `remaining` est le temps restant en secondes (0 sans session) et `minutes` la durée de session.

`POST /api/play` (sans code PIN) avec `{"action": …}` la pilote et renvoie le même objet :

| Action | Effet |
|--------|-------|
| `{"action":"start"}` | Lance une session de la durée de session, depuis zéro même si une session est en cours. |
| `{"action":"start","sessionMinutes":20}` | Pareil avec cette durée (1–60), qui devient la durée de session. |
| `{"action":"stop"}` | Termine la session par un rangement, sans finir le mouvement en cours. Ne fait rien sans session en cours. |

Erreurs : `409 {"error":"not_calibrated"}` avant la calibration, `409 {"error":"busy"}` pendant un rangement, une calibration ou un réglage de vitesse, `400 session_duration_out_of_range`, `400 invalid_request` pour une action inconnue.

Une session se termine par un rangement quand son temps est écoulé, sur `stop` et sur un rangement venu de n'importe quelle source. Le pilotage manuel (le joystick, ou une position envoyée par Home Assistant) y met fin aussitôt, sans rangement, et laisse la baguette à la personne. Fermer la page ou perdre la connexion ne l'arrête pas. Elle ne reprend jamais et ne survit pas à un redémarrage.

Chaque démarrage, fin, arrêt anticipé et refus est enregistré dans le [journal des sessions de jeu](#journal-des-sessions-de-jeu).

Pour changer la durée de session sans lancer de session, envoie `PUT /api/settings` avec seulement `{"sessionMinutes": 15}` (sans code PIN, comme `playSpeed`). Elle est écrite en flash une fois le robot au repos, et seulement si elle a changé.

### Programmation

Le robot lance des sessions de jeu tout seul, à 8 créneaux au plus. `GET /api/schedule` (sans code PIN) renvoie :

```json
{
  "enabled": true,
  "automatic": true,
  "slots": [
    {"start": "18:00", "days": 127, "minutes": 15},
    {"start": "10:00", "days": 96, "minutes": null}
  ],
  "restMinutes": 30,
  "dailyLimit": 8,
  "quietHours": {"enabled": false, "from": "22:00", "to": "07:00"},
  "zone": "Europe/Paris",
  "clockSet": true,
  "next": 1792771200
}
```

| Champ | Signification |
|-------|---------------|
| `enabled` | L'interrupteur Programmation : `false` met tous les créneaux en pause sans les supprimer. |
| `automatic` | Sessions automatiques : `false` refuse tout démarrage que le robot ferait tout seul (raison `automatic_off` dans le journal). |
| `slots` | 8 au plus. `start` est une heure locale, `HH:MM` ; `days` ses jours, sous forme de somme : lundi 1, mardi 2, mercredi 4, jeudi 8, vendredi 16, samedi 32, dimanche 64 (127 = tous les jours) ; `minutes` sa durée, de 1 à 60, ou `null` pour la durée de session, qu'un créneau ne change jamais. |
| `restMinutes` | Le temps de repos après une session, de 0 à 240 minutes, 0 = aucun (`rest_time`). |
| `dailyLimit` | Les sessions par jour (heure locale), qui que ce soit qui les ait lancées, de 0 à 50, 0 = aucune limite (`daily_limit`). |
| `quietHours` | Les heures calmes, de `from` à `to`, à cheval sur minuit si besoin (`quiet_hours`). |
| `zone` | Le fuseau horaire du robot (nom IANA), vide tant qu'aucun n'est enregistré. |
| `clockSet` | Si le robot a l'heure. Lecture seule. |
| `next` | La prochaine session de jeu, en secondes depuis 1970 UTC. `null` quand rien ne démarrera (un interrupteur est éteint, aucun créneau, tous dans les heures calmes) ou que l'horloge n'est pas réglée. Le temps de repos et la limite du jour peuvent encore la refuser. Lecture seule. |

🔒 `PUT /api/schedule` avec n'importe lesquels de ces champs les change et renvoie l'ensemble ; `slots` remplace la liste. Une `zone` s'envoie avec ses `offsets`, comme dans [`POST /api/time`](#horloge-du-robot) ; une fois enregistrée, elle passe avant le fuseau de qui règle l'horloge. Erreurs, sans rien changer : `400` avec `too_many_slots`, `slot_start_invalid`, `slot_days_invalid`, `slot_minutes_invalid`, `slot_duplicate` (la même heure un même jour), `rest_time_out_of_range`, `daily_limit_out_of_range`, `quiet_hours_invalid`, `invalid_zone` ou `invalid_request` ; `500 storage`.

Un créneau démarre une fois, quand l'horloge atteint sa minute, si le robot est calibré, au repos (`idle`) et qu'aucun firmware n'est en cours d'envoi. Sinon il est sauté, sans nouvel essai, et le journal enregistre `refused` avec `source` `schedule` ; si une session de jeu tourne déjà, elle continue et rien n'est enregistré. Un démarrage déjà passé quand l'horloge est réglée ou déplacée n'est pas rattrapé. Un créneau dans l'heure sautée au printemps ne démarre pas ce jour-là ; un créneau dans l'heure répétée en automne ne démarre que la première fois. Ces règles ne s'appliquent jamais à `POST /api/play` ni à l'interrupteur de session de jeu de Home Assistant.

### Journal des sessions de jeu

Le robot garde ses 50 derniers événements de session de jeu en flash, même après un redémarrage. Aucune donnée personnelle : seulement ce qui s'est passé, quand, d'où et pourquoi.

`GET /api/journal` (sans code PIN) les renvoie du plus récent au plus ancien :

```json
{
  "clock": {"set": true, "offset": 120, "zone": "Europe/Paris"},
  "sessionsToday": 2,
  "events": [
    {"id": 42, "what": "started", "source": "device_interface", "reason": null, "at": 1792771200, "ago": 30},
    {"id": 41, "what": "refused", "source": "home_assistant_mqtt", "reason": "not_calibrated", "at": null, "ago": 80},
    {"id": 40, "what": "ended", "source": "device_interface", "reason": null, "at": null, "ago": null}
  ]
}
```

| Champ | Signification |
|-------|---------------|
| `clock` | L'horloge du robot : `set` et, une fois réglée, le décalage UTC `offset` en minutes (positif à l'est) et le nom de fuseau IANA `zone` reçu (peut être vide). `offset` et `zone` valent `null` tant qu'elle n'est pas réglée. |
| `sessionsToday` | Les sessions de jeu lancées depuis minuit (selon le décalage de l'horloge), `null` tant que l'horloge n'est pas réglée. Compte aussi les sessions déjà sorties du journal, et reste juste après un redémarrage dès que l'horloge est de nouveau réglée. |
| `id` | Augmente de un à chaque événement, conservé au redémarrage. |
| `what` | `started` (démarrée) ; `ended` (la durée de session est écoulée) ; `stopped` (arrêtée avant la fin, voir `reason`) ; `refused` (un démarrage qui n'a pas eu lieu, voir `reason`). Relancer pendant une session enregistre un nouveau `started`. |
| `source` | D'où venait la commande : `device_interface` (l'interface du robot ou tout autre client de l'API), `home_assistant_mqtt`, `home_assistant_native`, `stop_button` (le bouton d'arrêt du robot ; sa `reason` est `stow`), ou `schedule` pour un créneau. `ended` garde la source du démarrage. Réservé pour plus tard : `paw_tap`. |
| `reason` | `null`, ou pour `refused` : `busy` (rangement, calibration ou réglage de vitesse en cours), `not_calibrated` et, pour les démarrages automatiques seulement (voir [Programmation](#programmation)), `rest_time`, `daily_limit`, `quiet_hours`, `automatic_off` ; pour `stopped` : `stop`, `stow`, `manual_control`, `calibration`, `speed_tuning`. |
| `at` | Quand, en secondes depuis 1970 UTC, ou `null` si on ne le sait pas. |
| `ago` | Les secondes écoulées depuis l'événement, ou `null` si on ne le sait pas (un événement sans heure d'avant un redémarrage). |

Un démarrage avec une durée de session hors limites (`400`) n'est pas un refus et n'est pas enregistré. Des valeurs peuvent s'ajouter : affiche celles que tu ne connais pas telles quelles.

### Horloge du robot

Le robot n'a pas d'horloge à lui et ne prend jamais l'heure sur internet ([ADR 0013](adr/0013-the-robot-clock-comes-from-the-browser-and-home-assistant.md), en anglais). L'heure NTP dont NetBird et WireGuard ont besoin pour leur chiffrement ne la règle pas. Après chaque démarrage, son horloge n'est pas réglée tant qu'on ne lui donne pas l'heure :

`POST /api/time` (sans code PIN) avec `{"epochMs":1792771200000,"offset":120,"zone":"Europe/Paris"}` la règle et renvoie `{"set":true,"sessionsToday":2}`. `epochMs` est en millisecondes depuis 1970 UTC, `offset` le décalage UTC actuel en minutes (UTC+02:00 donne `120`, UTC-05:00 donne `-300`), `zone` le nom de fuseau horaire IANA, facultatif. `offsets`, facultatif, donne les décalages UTC du fuseau pour les années à venir, pour que le robot suive les changements d'heure tout seul : 1 à 12 paires `[from, offset]` dans l'ordre, chaque décalage valant à partir de ce moment (secondes depuis 1970 UTC) jusqu'au suivant, par exemple `[[1792166400,120],[1792890000,60],[1806195600,120]]`. Sans lui, `offset` est gardé jusqu'au prochain appel. Une fois que la [programmation](#programmation) a un fuseau, un appel pour un autre fuseau ne règle que l'heure. L'interface du robot l'envoie à chaque chargement de page, l'intégration native en se connectant. Une heure avant 2024 ou après 2099, un décalage hors de -720…840 ou un fuseau avec d'autres caractères que des lettres, des chiffres, `/`, `_`, `+` et `-` (64 au plus) ou une liste `offsets` incorrecte renvoie `400 {"error":"invalid_time"}` ; un champ manquant ou du mauvais type `400 {"error":"invalid_request"}`.

L'horloge n'existe qu'en mémoire. Les événements enregistrés avant son réglage gardent leur âge (`ago`) et reçoivent leur heure (`at`) une fois qu'elle est réglée ; les événements sans heure d'avant un redémarrage restent sans heure.

### Quelle source

La `source` du journal vient de qui a envoyé la commande : une requête HTTP avec l'en-tête `X-CatWandConnect-Client: home_assistant`, ou une connexion `/ws` qui a envoyé `{"t":"hello","client":"home_assistant"}`, compte comme `home_assistant_native` ; les commandes MQTT comme `home_assistant_mqtt` ; tout le reste comme `device_interface`.

### Calibration

`GET /api/calibration` renvoie l'étape en cours et les valeurs enregistrées jusque-là :

```json
{"step":"horizontal_max","draft":{"horizontal":{"min":32,"max":120,"stow":90},"vertical":{"min":60,"max":120,"stow":90}}}
```

🔒 `POST /api/calibration` avec `{"action": …}` la pilote et renvoie le même objet :

| Action | Effet |
|--------|-------|
| `{"action":"start"}` | Lance la calibration à partir des limites de course actuelles. |
| `{"action":"nudge","axis":"horizontal","degrees":-5}` | Déplace l'axe de l'étape (les deux axes à l'étape `stow`) de ce nombre de degrés, à 20 °/s, n'importe où entre 0 et 180°. |
| `{"action":"mark"}` | Enregistre la position actuelle pour l'étape et passe à la suivante. Renvoie `400` avec `travel_order` ou `stow_out_of_travel` (et `axis`) si la position n'est pas acceptable. |
| `{"action":"confirm"}` | À l'étape `confirm`, enregistre les nouvelles limites et la position de repos, marque le robot comme calibré et le range. |
| `{"action":"cancel"}` | Abandonne la calibration en gardant les réglages précédents, et range le robot. |
| `{"action":"reverse","axis":"horizontal"}` | Seulement à l'étape du minimum ou du maximum de cet axe. Inverse le sens de l'axe sans bouger la baguette ni redémarrer : chaque angle de l'axe (brouillon, limites enregistrées et position de repos) est inversé (`a` → `180 − a`), le câblage est enregistré avec le nouveau sens, et l'axe reprend à son étape de minimum. `400 invalid_request` à toute autre étape. |

Les étapes sont, dans l'ordre : `horizontal_min`, `horizontal_max`, `vertical_min`, `vertical_max`, `stow`, puis `sweep` (le robot parcourt les quatre coins des nouvelles limites et revient seul à la position de repos), puis `confirm`. Le rangement et le pilotage manuel abandonnent aussi la calibration.

### Réglage des vitesses

`GET /api/speed-tuning` renvoie `{"active":false}`, ou pendant le réglage :

```json
{"active":true,"target":"speed","axis":"horizontal","bound":"max","speed":110}
```

Pendant le réglage de l'accélération, `target` vaut `accel`, `speed` est la vitesse maximale de l'axe (celle des mouvements) et `accel` l'accélération essayée, en °/s² :

```json
{"active":true,"target":"accel","axis":"horizontal","bound":"max","speed":90,"accel":410}
```

🔒 `POST /api/speed-tuning` avec `{"action": …}` le pilote et renvoie le même objet :

| Action | Effet |
|--------|-------|
| `{"action":"start","axis":"horizontal","bound":"max"}` | Commence à balayer l'axe entre ses limites de course à sa vitesse maximale (`max`) ou minimale (`min`) actuelle ; l'autre axe reste immobile. `400 invalid_request` avant la calibration, pendant un rangement ou une calibration. |
| `{"action":"start","axis":"horizontal","target":"accel"}` | Réglage de l'accélération : lance de courts allers-retours sur la moitié centrale des limites de course de l'axe, chacun depuis l'arrêt avec une pause de 0,6 s à chaque bout, à la vitesse maximale de l'axe et à son accélération actuelle ; l'autre axe reste immobile. Refusé dans les mêmes cas qu'une vitesse. `target` vaut `speed` par défaut. |
| `{"action":"faster"}` / `{"action":"slower"}` | Un cran : 2 °/s en dessous de 30 °/s, 5 °/s jusqu'à 90 °/s, 10 °/s au-delà. Une vitesse maximale reste entre 10 et 360 °/s, une minimale entre 1 et 360 °/s. Pendant le réglage de l'accélération, plus nerveux / plus doux : 20 °/s² en dessous de 200 °/s², 50 °/s² jusqu'à 500 °/s², 100 °/s² au-delà, entre 20 et 2000 °/s². |
| `{"action":"keep"}` | Enregistre la vitesse (ou l'accélération, comme `maxAccel`) essayée et range le robot. Garder une vitesse maximale inférieure ou égale à la minimale ramène la minimale au dixième de la nouvelle maximale. Une vitesse minimale qui n'est pas inférieure à la maximale renvoie `400 min_speed_out_of_range` et le réglage continue. |
| `{"action":"cancel"}` | Garde la valeur précédente et range le robot. |

Le rangement et le pilotage manuel terminent aussi le réglage des vitesses et celui de l'accélération, sans enregistrer.

### Identité et infos

`GET /api/info` renvoie ce qu'affiche la page Infos :

```json
{"name":"CatWandConnect","hostname":"catwandconnect-3f9a.local","defaultHostname":"catwandconnect-3f9a.local","version":"0.2.0","api":1,"id":"3f9a12c4","channel":"stable",
 "chipFamily":"ESP32","chip":"ESP32-D0WD-V3",
 "chipRevision":3,"cores":2,"cpuMhz":240,"flashMb":4,"freeHeap":182000,"mac":"24:6F:28:00:00:01",
 "ssid":"Home","ip":"192.168.1.20","rssi":-61,"uptime":3600,"temperature":47.5}
```

`api` est la [version de l'API](#version-de-lapi) et `id` l'identifiant d'appareil (le même que l'enregistrement TXT `id`). `channel` est le Canal de mise à jour du robot (`stable` ou `beta`, voir [Réglages](#réglages)) et `chipFamily` sa famille de puce telle que la nomme le [flux de mises à jour](#flux-de-mises-à-jour) : `ESP32`, `ESP32-S3` ou `ESP32-C3` ; `chip` est le modèle exact. `uptime` est en secondes, `rssi` en dBm et `temperature` en °C. Le capteur interne est approximatif : regarde-le comme une tendance.

`GET /api/diagnostics` renvoie le rapport de diagnostic en texte brut (`text/plain`) : version du firmware, puce, un identifiant d'appareil aléatoire (tiré une fois, gardé en flash, non personnel, pour que le support puisse regrouper les rapports d'un même robot sans son adresse MAC), raison du dernier redémarrage, durée de fonctionnement, mémoire, état du code PIN, état du Wi-Fi et de Home Assistant (MQTT), réglages, câblage et les 200 dernières lignes de log (12 Ko au plus). Il est anonymisé par défaut : le nom du robot et son nom d'hôte (sauf s'ils sont ceux par défaut), le réseau Wi-Fi, les adresses IP et MAC, l'adresse du broker et l'utilisateur MQTT sont remplacés par des marqueurs comme `<wifi-network>`, y compris dans les lignes de log. `GET /api/diagnostics?full=1` les garde, pour un usage local uniquement. Le mot de passe MQTT n'est jamais inclus.

`/api/diagnostics/pending` contient le rapport en attente, un problème décrit sur le hotspot et envoyé plus tard :

| Méthode | Corps | Réponse |
|---|---|---|
| `GET` | | `{"pending": true, "description": "...", "report": "..."}` ou `{"pending": false}` |
| `PUT` | `{"description": "..."}` | Enregistre la description (600 caractères au plus) avec le rapport anonymisé que le robot construit lui-même, en remplaçant le précédent. Le rapport garde son résumé et ses lignes de log les plus récentes dans la limite de 3 Ko. `400` sans description. |
| `DELETE` | | Le supprime. |

Le robot ne l'envoie jamais : l'interface du robot le propose sur l'écran principal une fois le robot sur le réseau de son propriétaire.

```text
CatWandConnect diagnostic report
Redacted: yes

Firmware: 0.1.0-beta.2
Last reset: power-on
Wi-Fi network: <wifi-network>
...
Recent log:
[    1.204] [wifi] connecting to "<wifi-network>"
```

🔒 `PUT /api/device` avec `{"name":"CatWandConnect salon"}` renomme le robot et renvoie `{"name":…,"hostname":"catwandconnect-salon.local","restart":true}`. Le robot redémarre environ une seconde plus tard.

- **Noms valides :** 1 à 32 octets, sans caractère de contrôle, avec au moins une lettre ou un chiffre. Sinon la requête renvoie `400` avec `invalid_name`.
- **Noms dérivés :** le nom d'hôte est le nom en ASCII minuscule, sans accents, les autres caractères étant remplacés par des tirets. Le hotspot s'appelle `<name>-XXXX`.

### Mise à jour du firmware

🔒 `POST /api/update` avec un corps `multipart/form-data` contenant l'image de l'application (`firmware.bin`, le fichier `-ota.bin` d'une version publiée).

- **Avant d'écrire**, le robot vérifie que le fichier est une image ESP compilée pour sa puce. Il refuse `not_firmware` et `wrong_chip` avec `400`.
- **Par l'accès à distance** (la requête vient de `100.64.0.0/10`, une adresse de tailnet, ou du réseau NetBird du robot), l'envoi demande aussi l'en-tête `X-Remote-Confirm: 1`, que l'interface du robot envoie après une deuxième confirmation. Sans lui : `428 {"error":"remote_confirm_required"}`, rien n'est écrit.
- **Pendant l'écriture**, il arrête le pilotage manuel et écrit l'image dans l'emplacement OTA inactif. Seule une image complète et vérifiée est marquée comme démarrable.
- **Succès :** `200 {"ok":true,"restart":true}`, et le robot redémarre sur le nouveau firmware environ une seconde plus tard.
- **Échec :** `400 {"error":"update_failed","detail":"…"}`, aussi quand une autre mise à jour est en cours de réception. Une requête sans fichier reçoit `not_firmware`, et rien ne redémarre. Si l'envoi est interrompu, le robot continue avec son firmware actuel et accepte tout de suite un nouvel envoi. Un envoi qui n'envoie plus rien est abandonné au bout de 20 secondes, ou de 3 secondes si un nouvel envoi valide commence.

Les réglages, la calibration, le Wi-Fi, le nom, le code PIN et le Canal de mise à jour sont en NVS et sont conservés. Une session de jeu en cours se termine au début de la mise à jour. Exemple : `curl -F firmware=@catwandconnect-esp32-ota.bin http://catwandconnect-3f9a.local/api/update`.

#### Flux de mises à jour

Le robot ne télécharge jamais lui-même ses mises à jour ([ADR 0012](adr/0012-the-browser-fetches-updates-for-the-robot.md)). L'interface du robot et l'intégration native lisent le **flux de mises à jour**, `https://vistorx.github.io/CatWandConnect/flasher/channels.json` (servi avec `Access-Control-Allow-Origin: *`), prennent l'entrée du `channel` du robot, et la proposent quand sa `version` est strictement plus récente que celle du robot (SemVer avec pré-versions, un `v` initial ignoré : `0.2.0-beta.3` < `0.2.0-beta.10` < `0.2.0`). Elles téléchargent `ota[chipFamily]`, relatif à l'URL du flux, et l'envoient à `POST /api/update` :

```json
{
  "stable": {"version": "0.2.0", "tag": "v0.2.0",
             "notes": "https://github.com/vistorx/CatWandConnect/releases/tag/v0.2.0",
             "summary": "Premier paragraphe du changelog de la version, texte brut, peut être vide",
             "ota": {"ESP32": "stable/catwandconnect-esp32-ota.bin",
                     "ESP32-S3": "stable/catwandconnect-esp32s3-ota.bin",
                     "ESP32-C3": "stable/catwandconnect-esp32c3-ota.bin"}},
  "beta": {"version": "0.3.0-beta.1", "tag": "v0.3.0-beta.1", "notes": "…", "summary": "…", "ota": {"…": "…"}}
}
```

Un canal sans version publiée est absent. Les images sont les fichiers `-ota.bin` des versions publiées, copiés à côté du flux parce qu'un navigateur ne peut pas télécharger les fichiers des versions GitHub (pas de CORS).

`POST /api/update/available` avec `{"version":"0.2.0-beta.4","notes":"https://…"}` indique au robot la version la plus récente que le flux propose pour son canal, pour l'entité Firmware de MQTT ; `{"version":""}` l'efface. Sans code PIN : cela ne change que ce qu'affiche Home Assistant. Le robot la garde en mémoire jusqu'à son redémarrage et renvoie `200` avec ce qu'il a enregistré ; `400 invalid_request` sans chaîne `version` (32 caractères au plus, `notes` 200). L'interface du robot l'envoie après chaque vérification.

### Réglages Home Assistant (MQTT)

`GET /api/mqtt` renvoie `{"enabled":false,"host":"","port":1883,"user":"","passwordSet":false,"connected":false,"error":"","baseTopic":"catwandconnect/catwandconnect"}`. Le mot de passe n'est jamais renvoyé.

🔒 `PUT /api/mqtt` avec n'importe lesquels de `enabled`, `host`, `port`, `user` et `password` les enregistre et se reconnecte ; sans `password`, le mot de passe actuel est gardé. Renvoie le même objet que `GET`.

- **Invalide :** `400` avec `mqtt_host_required` (activation sans broker) ou `mqtt_port_invalid`.
- **`error`** indique le dernier échec de connexion : `unreachable`, `bad_credentials` ou `refused`.

### Accès à distance

Désactivé par défaut ([ADR 0015](adr/0015-the-robot-connects-to-the-owners-remote-access-provider.md)). Le propriétaire choisit un fournisseur d'accès à distance : Tailscale, NetBird ou WireGuard. `GET /api/remote-access` renvoie :

```json
{"enabled": true, "state": "connected_relay", "provider": "netbird", "managementUrl": "https://api.netbird.io",
 "providers": [{"id": "tailscale", "available": true, "routes": true}, {"id": "netbird", "available": true, "routes": false},
               {"id": "wireguard", "available": true, "routes": false}],
 "address": "100.92.4.7", "deviceName": "catwandconnect-3f9a", "keyExpiry": null, "problem": null, "routes": false, "viaRemoteAccess": false}
```

| Champ | Signification |
|---|---|
| `enabled` | Le propriétaire l'a activé. |
| `state` | `off`, `connecting`, `connected` (WireGuard : le serveur du propriétaire a répondu à l'échange de clés), `connected_direct` (au moins un appareil joint le robot sans le relais du fournisseur ; jamais avec NetBird ni WireGuard), `connected_relay`, `key_expired` (le fournisseur a refusé la clé : en coller une nouvelle), `error` (le client n'a pas pu démarrer, ou le serveur WireGuard ne répond pas ; nouvel essai ensuite), `unsupported` (la carte n'a pas de PSRAM, dont l'accès à distance a besoin ; il reste désactivé même s'il avait été activé) ou `restart_required` (le client NetBird ne démarre qu'une fois par démarrage du robot : une fois qu'il a tourné, réactiver l'accès à distance, avec une nouvelle clé ou un autre fournisseur, demande un redémarrage ; le robot redémarre tout seul environ 3 s plus tard et se connecte après). |
| `provider` | Le fournisseur choisi, même désactivé : `tailscale` (par défaut), `netbird` ou `wireguard`. |
| `managementUrl` | Le serveur de gestion NetBird : `https://api.netbird.io` pour NetBird cloud, ou celui du propriétaire. Avec Tailscale, le serveur Headscale du propriétaire, ou `""` pour celui de Tailscale. Toujours `""` avec WireGuard : le serveur est dans sa configuration, jamais renvoyée. |
| `providers` | Les fournisseurs de ce firmware : `id`, `available` (`false` sur une carte sans PSRAM) et `routes`. |
| `address` | L'adresse IPv4 du robot sur le réseau privé (le tailnet, le réseau NetBird ou le tunnel WireGuard), `""` tant qu'elle n'est pas connue. Ouvre `http://<address>/` depuis un appareil du même réseau. |
| `deviceName` | Le nom du robot sur le réseau privé : son nom d'hôte. |
| `keyExpiry` | Quand la clé du robot expire (temps Unix), `null` si jamais ou pas connu (toujours avec NetBird et WireGuard). |
| `problem` | Ce qui empêche la connexion, quand le robot le sait, sinon `null` : `server_unreachable` (le serveur Headscale du propriétaire n'a pas répondu comme tel au bout de 30 s : mauvaise adresse, injoignable, ou certificat qui ne vient pas d'une autorité publique ; le robot continue d'essayer). Avec WireGuard : `no_time` (aucun serveur NTP n'a donné l'heure), `server_not_found` (le nom du serveur), `no_handshake` (le serveur ne répond pas depuis 90 s), `overlaps_home` (le tunnel utilise les adresses du réseau de la maison, donc le robot ne l'ouvre pas), et, une fois connecté, `ranges_left_out` (une partie des `AllowedIPs` recouvre le réseau de la maison et n'est pas utilisée). |
| `routes` | Le fournisseur choisi peut proposer des routes vers d'autres appareils du réseau de la maison (Tailscale oui, les autres non). Pas utilisé : le robot relaie lui-même l'image de la caméra ([Caméra](#caméra)). |
| `viaRemoteAccess` | Cette requête est arrivée par l'accès à distance : depuis `100.64.0.0/10` (Tailscale, et NetBird par défaut) depuis le réseau NetBird du robot, ou par le tunnel WireGuard. |

La clé n'est jamais renvoyée, ni écrite dans le journal, ni mise dans le rapport de diagnostic. Le rapport masqué cache l'adresse et le nom du robot sur le réseau privé, et indique seulement `self-hosted` pour le serveur du propriétaire (Headscale, ou un serveur de gestion NetBird autre que NetBird cloud).

🔒 `PUT /api/remote-access` :

- `{"enabled":true,"provider":"tailscale","key":"tskey-auth-…"}` enregistre la clé et rejoint le tailnet. Avec `"managementUrl":"https://headscale.example.com"`, il passe par le serveur Headscale du propriétaire, avec une de ses clés de pré-authentification (`hskey-auth-…`) ; `""` est le serveur de Tailscale, et absent, le serveur actuel est gardé si Tailscale est déjà le fournisseur. Le robot n'utilise jamais le serveur de Tailscale quand un autre est réglé.
- `{"enabled":true,"provider":"netbird","key":"A616097E-FCF0-48FA-9354-CA4A61142761","managementUrl":"https://netbird.example.com"}` enregistre la clé de configuration et rejoint le réseau NetBird. `managementUrl` est facultatif : `""` ou absent, c'est NetBird cloud (absent, le serveur actuel est gardé si NetBird est déjà le fournisseur).
- `{"enabled":true,"provider":"wireguard","key":"[Interface]\nPrivateKey = …"}` enregistre la configuration client WireGuard (tout le texte, 4096 caractères au plus) et se connecte au serveur. Voir [ce qui passe par le tunnel](remote-access.fr.md#ce-qui-passe-par-le-tunnel). `managementUrl` est ignoré.
- `provider` est facultatif : absent, c'est le fournisseur choisi. Une nouvelle clé, un autre fournisseur ou un autre serveur alors qu'il est activé remplace l'appareil : le robot quitte le réseau puis le rejoint avec eux. `{"enabled":true}` sans clé garde la clé actuelle.
- `{"enabled":false}` déconnecte, efface les clés d'appareil du robot et oublie la clé. Le choix du fournisseur et son serveur restent.
- Renvoie le même objet que `GET`, avec `state` à `connecting` ou `off` tout de suite ; la connexion prend quelques secondes.
- **Invalide :** `400` avec `invalid_request` (pas de booléen `enabled`), `invalid_provider` (ni `tailscale`, ni `netbird`, ni `wireguard`), `key_required` (activation sans clé, ou avec un autre fournisseur ou serveur), `invalid_key` (Tailscale : pas `tskey-` suivi de lettres, chiffres et tirets, 120 caractères au plus ; avec un serveur Headscale : ni `hskey-auth-…`, ni une ancienne clé de 48 caractères ; NetBird : pas une clé de configuration, un UUID comme `A616097E-FCF0-48FA-9354-CA4A61142761`), `invalid_url` (pas `https://` suivi d'un nom d'hôte ou d'une adresse IPv4, d'un port facultatif et d'un `/` final facultatif, 127 caractères au plus), pour un serveur Headscale aussi `url_not_https`, `url_path` (quelque chose après l'hôte et le port) et `url_too_long` (un nom d'hôte de plus de 63 caractères), ou `unsupported` (pas de PSRAM). Pour une configuration WireGuard, un de ceux-ci : `wg_empty`, `wg_too_long`, `wg_syntax`, `wg_private_key`, `wg_public_key`, `wg_preshared_key`, `wg_no_address`, `wg_address`, `wg_several_addresses`, `wg_no_peer`, `wg_several_peers`, `wg_no_endpoint`, `wg_endpoint`, `wg_endpoint_ipv6`, `wg_no_allowed_ips`, `wg_allowed_ips`, `wg_too_many_ranges` (plus de 8), `wg_allowed_everything` (`0.0.0.0/0` avec une adresse en `/32`), `wg_number` (`ListenPort`, `MTU` ou `PersistentKeepalive`).

### Caméra

L'adresse de la caméra : une caméra IP dont l'interface du robot affiche l'image derrière le joystick ([Caméra](camera.fr.md)), avec l'identifiant facultatif de la caméra. Sur une carte avec PSRAM, le robot relaie l'image (le relais de la caméra, plus bas) ; sinon le navigateur la charge directement depuis la caméra. `GET /api/camera` (sans PIN : l'écran principal en a besoin) renvoie :

```json
{"address": "http://192.168.1.50:8080/video", "mode": "stream", "relay": true, "credentials": true, "relayAvailable": true, "rtspAvailable": true, "relayed": true}
```

| Champ | Signification |
|---|---|
| `address` | L'adresse de l'image, `""` sans caméra. Ne contient jamais d'identifiant. |
| `mode` | `stream` : un flux MJPEG, affiché tel quel, ou une caméra RTSP (toujours `stream`). `snapshot` : une image JPEG, rechargée environ chaque seconde. |
| `relay` | Le choix du propriétaire : afficher l'image via le robot (activé par défaut). |
| `credentials` | Si un identifiant de caméra (nom d'utilisateur et mot de passe) est enregistré. L'identifiant lui-même n'est jamais renvoyé. |
| `relayAvailable` | Si cette carte peut relayer : elle a de la PSRAM. Sans elle, ni relais ni identifiant. |
| `rtspAvailable` | Si elle peut relayer les caméras `rtsp://` : un ESP32-S3 avec PSRAM. |
| `relayed` | Si la page charge l'image depuis `GET /api/camera/stream` : la carte peut relayer, l'adresse est en `http://` ou `rtsp://`, et le relais est activé (un identifiant ou `rtsp://` l'active toujours). Sinon elle charge `address` elle-même. |

Toute personne qui peut ouvrir la page du robot peut lire l'adresse, jamais l'identifiant. L'adresse est une donnée personnelle : le rapport de diagnostic masqué l'affiche comme `<camera>`, son hôte comme `<camera-host>` et le nom d'utilisateur comme `<camera-user>` ; le mot de passe n'est jamais dans le rapport. Le robot ne les écrit jamais dans son log et ne les envoie pas à Home Assistant.

🔒 `PUT /api/camera` avec `{"address":"http://192.168.1.50:8080/video","mode":"stream","user":"admin","password":"…"}` l'enregistre (gardée en flash après les redémarrages et les mises à jour) et renvoie le même objet que `GET`. `{"address":""}` retire la caméra et son identifiant. `mode` est facultatif (`stream` s'il manque) ; `relay` (`true`/`false`) est facultatif, gardé s'il manque. `user` et `password` sont facultatifs : absents ou vides, ceux enregistrés sont gardés tant que l'adresse reste sur la même caméra (même protocole, même hôte, même port) ; une autre ne les reçoit jamais. `"credentials": false` oublie l'identifiant. Un `utilisateur:motdepasse@` dans l'adresse est déplacé dans l'identifiant.

- **Invalide :** `400` avec `invalid_camera_address` (ni vide ni `http://`, `https://` ou `rtsp://` avec un hôte, plus de 200 caractères, ou des espaces, guillemets, `<`, `>`, `\`, `` ` `` ou caractères non ASCII), `invalid_camera_mode`, `invalid_camera_user` (plus de 64 caractères, un deux-points, des caractères non ASCII, ou un mot de passe sans nom d'utilisateur), `invalid_camera_password` (plus de 64 caractères ou des caractères non ASCII), `camera_relay_unsupported` (un identifiant sur une carte sans PSRAM), `camera_rtsp_unsupported` (une adresse `rtsp://` sur une carte sans PSRAM) ou `camera_relay_https` (un identifiant avec une adresse `https://` : le relais ne parle pas TLS). `500 {"error":"storage"}` si l'écriture en flash a échoué.

`GET /api/camera/stream` (sans PIN, comme `GET /api/camera`) est le relais de la caméra : le robot se connecte à la caméra (délai de 3 s), avec l'identifiant enregistré une fois que la caméra le demande (Digest avec MD5, ou Basic), et transmet sa réponse avec le `Content-Type` de la caméra : le flux MJPEG au fur et à mesure pour `stream`, un JPEG par requête pour `snapshot` (la page ajoute `?_=<heure>` pour éviter le cache). Le robot ferme la connexion à la caméra dès que le navigateur s'en va. Deux images relayées à la fois au plus.

Pour une caméra `rtsp://`, le robot ouvre son flux RTSP (RTP sur TCP, ou sur UDP quand la caméra refuse le TCP ou n'envoie rien par là) et remballe sa vidéo sans la décoder :

- **H.264** : `Content-Type: video/mp4; codecs="avc1.…"`, un MP4 fragmenté en direct pour les Media Source Extensions : un en-tête, puis un `moof` + `mdat` par image, à partir d'une image clé. Quand le navigateur ne suit pas, des images entières sont sautées jusqu'à la prochaine image clé. L'en-tête revient si la caméra change ses paramètres en route.
- **JPEG** : `multipart/x-mixed-replace`, comme une caméra MJPEG.

La réponse peut mettre jusqu'à 20 s environ à commencer, le temps que le robot attende une image clé. Expérimental : testé seulement avec des serveurs de test.

- **Erreurs :** `404 camera_not_relayed` (pas de caméra, ou `relayed` vaut `false`), `503 camera_busy` (deux images déjà relayées, ou le robot manque de mémoire), `502 camera_auth` (la caméra a refusé l'identifiant ; le robot ne le renvoie ensuite qu'après un `PUT /api/camera`, ou 30 minutes plus tard), `502 camera_unreachable` (pas de connexion, ou pas de réponse en 3 s), `502 camera_bad_response` (un autre statut, ou pas une image). Pour `rtsp://` aussi `502 camera_h265` (la caméra envoie du H.265), `502 camera_codec` (une autre vidéo que le robot ne sait pas transmettre, ou aucune), `502 camera_silent` (la caméra a accepté, puis aucune image utilisable n'est arrivée) et `502 camera_too_large` (ses images dépassent 512 Ko).

#### Recherche de caméras

Trouve les caméras ONVIF du réseau de la maison et lit leurs flux, pour remplir l'adresse de la caméra. **Expérimental :** testé seulement avec des caméras simulées. Chaque requête demande le code PIN, `GET` compris : elle liste des appareils du réseau. Une recherche à la fois, seulement à la demande, et seulement avec des appareils du sous-réseau Wi-Fi du robot, jamais par l'accès à distance.

| Requête | Effet |
|---|---|
| 🔒 `POST /api/camera/search` avec `{}` | Interroge tout le réseau (WS-Discovery, environ 4 s). |
| 🔒 `POST /api/camera/search` avec `{"address":"192.168.1.50"}` | Interroge une caméra par son adresse IPv4, avec `:port` si tu le connais : d'abord WS-Discovery, puis les ports courants de l'ONVIF (6 s au plus). |
| 🔒 `POST /api/camera/search/read` avec `{"address":"192.168.1.50:2020","user":"admin","password":"…"}` | Lit les flux d'une caméra de la dernière recherche, désignée par son `address` dans `cameras` (15 s au plus). `user` et `password` sont facultatifs ; ils ne servent qu'à cette requête, et ne sont jamais enregistrés, renvoyés ni écrits dans le log. |
| 🔒 `GET /api/camera/search` | L'état et les résultats. |

Les deux `POST` répondent `202` avec le même objet que `GET` ; interroge `GET` environ deux fois par seconde jusqu'à ce que `state` vaille `done` ou `error` :

```json
{
  "state": "done", "error": null,
  "cameras": [{"address": "192.168.1.50:2020", "name": "Living room", "hardware": "C1"}],
  "camera": {"address": "192.168.1.50:2020", "streams": [
    {"name": "subStream", "codec": "h264", "width": 640, "height": 360, "fps": 15,
     "address": "rtsp://192.168.1.50/sub", "snapshot": "http://192.168.1.50/snap.jpg", "snapshotLogin": true,
     "loginInside": false, "playable": true, "recommended": true}]}
}
```

- `state` : `idle`, `searching`, `reading`, `done` ou `error`. `error`, avec cet état seulement : `camera_auth` (mauvais identifiant, ou il en faut un), `camera_unreachable`, `camera_bad_response` (pas une réponse ONVIF), `camera_no_stream`, `no_wifi` ou `low_memory`.
- `cameras` : 16 au plus ; `name` et `hardware` peuvent être vides. `camera` : la dernière caméra lue, 12 flux au plus, sinon `null`. Le robot oublie les résultats après 10 minutes.
- `codec` : `h264`, `h265`, `jpeg`, `mpeg4` ou `unknown` ; `playable` vaut `true` pour `h264` et `jpeg`. `width`, `height` et `fps` valent `0` quand la caméra ne les donne pas.
- `address` (`rtsp://`) et `snapshot` (`http://`) valent `""` quand la caméra n'en a pas donné d'utilisable. Elles pointent toujours vers la caméra qui a répondu, quel que soit l'hôte qu'elle a écrit, et ne contiennent jamais d'identifiant ; `loginInside` indique qu'une adresse a été écartée parce que son chemin en contient un. `snapshotLogin` vaut `false` quand l'instantané s'est affiché sans identifiant.
- `recommended` : le plus petit flux H.264 d'environ 360 lignes ou plus, sinon le plus grand en dessous, sinon la même chose parmi les flux JPEG.
- **Invalide :** `400` avec `invalid_search_address`, `not_home_network` (une adresse hors du sous-réseau Wi-Fi du robot), `invalid_camera_user` ou `invalid_camera_password` ; `404 camera_not_found` (absente de la dernière recherche) ; `409` avec `camera_search_busy` ou `no_wifi` ; `503 low_memory`.

Les noms, les adresses et l'identifiant sont des données personnelles : la recherche ne les écrit jamais dans le log. Chaque étape y laisse une ligne qui commence par `[onvif]` (nombre de questions et de réponses, statut HTTP, code d'erreur, décalage d'horloge, codecs et tailles), pour comprendre un échec à partir d'un rapport de diagnostic.

### Matériel

`GET /api/hardware` renvoie le câblage et les broches autorisées sur cette puce :

```json
{
  "chip": "ESP32",
  "allowedPins": [4, 13, 14, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33],
  "stopButtonPin": null,
  "axes": {
    "horizontal": {"pin": 18, "inverted": false, "minPulse": 400, "maxPulse": 2200},
    "vertical":   {"pin": 19, "inverted": false, "minPulse": 600, "maxPulse": 2400}
  }
}
```

🔒 `PUT /api/hardware` avec n'importe quel sous-ensemble de `axes`, `stopButtonPin` ou les deux le modifie.

- **Les broches autorisées** sont celles que la puce peut utiliser sans danger. Les broches de la flash, de la PSRAM, de l'USB, de la console série, de configuration au démarrage (strapping) et celles en entrée seule sont exclues, et les deux servos ne peuvent pas partager une broche.
- **`stopButtonPin`** est le GPIO du [bouton d'arrêt](wiring.fr.md#bouton-darrêt) facultatif, relié à GND (le robot active la résistance de tirage interne de la broche), ou `null` s'il n'y en a pas, la valeur par défaut. Ce doit être une broche autorisée qui ne pilote aucun servo. Absent d'un `PUT`, il ne change pas. Le modifier n'efface jamais la calibration. Un appui range la baguette comme `POST /api/stow` ; pendant un rangement, il ne fait rien.
- **Les impulsions** (`minPulse` à 0°, `maxPulse` à 180°) doivent être entre 300 et 2700 µs, avec au moins 500 µs d'écart.
- **Valide :** `200` avec le nouveau câblage plus `"restart": true`, et le robot redémarre environ une seconde plus tard pour l'appliquer. `"calibrationReset": true` signifie que le changement de sens ou de plage d'impulsions a rendu les anciennes limites de course sans objet : la calibration est oubliée et les mouvements reviennent à 60°–120°.
- **Invalide :** `400` avec `pin_not_allowed`, `pin_duplicate` ou `pulse_out_of_range`, plus `axis` ; ou `stop_button_pin_not_allowed` ou `stop_button_pin_duplicate` (la broche pilote un servo), sans `axis`.

### Réglages

`GET /api/settings` renvoie les réglages du Robot core :

```json
{
  "playSpeed": 0.6,
  "calibrated": false,
  "axes": {
    "horizontal": {"min": 60, "max": 120, "stow": 90, "maxSpeed": 90, "minSpeed": 9, "maxAccel": 360, "pauseMin": 0, "pauseMax": 2},
    "vertical":   {"min": 60, "max": 120, "stow": 90, "maxSpeed": 90, "minSpeed": 9, "maxAccel": 360, "pauseMin": 0, "pauseMax": 2}
  },
  "sessionMinutes": 10,
  "channel": "stable"
}
```

| Champ | Signification | Plage valide |
|-------|---------------|--------------|
| `playSpeed` | Le curseur de vitesse de l'écran principal : le pilotage manuel va à `minSpeed` à 0,1 et à `maxSpeed` à 1, linéairement entre les deux. | 0.1–1 |
| `calibrated` | Si la calibration a été faite. D'ici là, les mouvements restent dans 60°–120° quoi que disent `min` et `max`. Lecture seule : seule la calibration le définit. | |
| `min`, `max` | Limites de course, en degrés. | 0–180, `min` < `max` |
| `stow` | Position de repos, en degrés. | entre `min` et `max` |
| `maxSpeed` | Vitesse maximale, en °/s. | 10–360 |
| `minSpeed` | Vitesse minimale, en °/s : la vitesse du pilotage manuel en bas du curseur de vitesse. Par défaut, le dixième de `maxSpeed`. | de 1 à moins que `maxSpeed` |
| `maxAccel` | Accélération, en °/s². | 20–2000 |
| `pauseMin`, `pauseMax` | Plage de pause, en secondes : combien de temps l'axe se repose entre deux mouvements d'une session de jeu. `0` signifie sans arrêt. | 0–60, `pauseMin` ≤ `pauseMax` |
| `sessionMinutes` | Durée de session : combien de temps dure une session de jeu, en minutes. Nombres entiers. | 1–60 |
| `channel` | Canal de mise à jour : les versions proposées au robot. Gardé en NVS, à part des réglages du cœur du robot, après un redémarrage ou une mise à jour. Tant qu'il n'est pas choisi, il suit le firmware en cours : `beta` pour une version `-beta`, `stable` sinon. | `stable`, `beta` |

🔒 `PUT /api/settings` (sauf un corps ne contenant que `playSpeed` et/ou `sessionMinutes`) avec un corps JSON contenant n'importe quel sous-ensemble de ces champs les modifie ; les champs absents gardent leur valeur. Les réglages sont validés comme un tout :

- **Valide :** `200` avec l'ensemble des nouveaux réglages. Ils sont enregistrés et survivent aux redémarrages et aux mises à jour du firmware.
- **Invalide :** `400` avec `{"error":"<code>","axis":"horizontal"|"vertical"}`, et rien ne change. Les codes sont `travel_order`, `travel_out_of_range`, `stow_out_of_travel`, `speed_out_of_range`, `min_speed_out_of_range`, `accel_out_of_range`, `pause_out_of_range`, `pause_order`, `play_speed_out_of_range` et `session_duration_out_of_range` (ces deux-là sans `axis`), `invalid_channel` (seul, sans `axis`) et `invalid_json`.

Chaque `PUT` réussi écrit en flash : envoie-le quand une valeur est fixée, pas à chaque cran du curseur.

### Wi-Fi

| Requête | Réponse |
|---------|---------|
| `GET /api/wifi/status` | `{"mode":"hotspot"\|"connecting"\|"connected","failed":bool,"ssid":"…","ip":"…","host":"catwandconnect-3f9a.local","hotspot":bool,"failedSsid":"…"}`. `failed` vaut true quand la dernière tentative a échoué. `hotspot` vaut true tant que le hotspot `CatWandConnect-XXXX` est actif. `failedSsid` donne le réseau qu'un changement depuis le réseau habituel n'a pas pu rejoindre, pendant que le robot revient (puis est revenu) sur le réseau précédent ; vide sinon. |
| `GET /api/wifi/networks` | `{"scanning":true}` pendant une recherche (interroge à nouveau), puis `{"scanning":false,"networks":[{"ssid":"…","rssi":-60,"secure":true}]}`. |
| 🔒 `POST /api/wifi` | Champs de formulaire `ssid` et `password`. Renvoie 202 et se connecte en arrière-plan (environ 1 s plus tard quand la demande vient du réseau habituel, pour que la réponse parte) ; suis la progression avec `/api/wifi/status`. Accepté depuis le hotspot et depuis le réseau habituel. Le nouveau réseau n'est enregistré qu'une fois rejoint ; si un changement demandé depuis le réseau habituel échoue, le robot revient sur le réseau précédent, puis ouvre son hotspot si ça échoue aussi ([ADR 0011](adr/0011-wifi-change-falls-back-to-the-previous-network.md), en anglais). |

### Fichiers de l'interface

`/` sert la page de configuration du Wi-Fi tant que le robot n'est pas sur un réseau Wi-Fi, et l'écran principal ensuite. Les fichiers de l'interface (`/app.js`, `/lang/en.json`, `/manifest.webmanifest`, …) sont servis compressés en gzip.

## Home Assistant (MQTT)

Quand c'est activé dans les Réglages, le robot se connecte à un broker MQTT et s'annonce avec la découverte MQTT de Home Assistant. La configuration est décrite dans [Home Assistant](home-assistant.fr.md). Les topics utilisent le nom d'hôte du robot, par exemple `catwandconnect/catwandconnect-salon`, noté `<base>` ci-dessous.

| Topic | Sens | Contenu |
|-------|------|---------|
| `<base>/status` | robot → | `online` / `offline` (retenu ; `offline` est le dernier message, « last will ») |
| `<base>/state` | robot → | `{"h":92,"v":88,"hs":90,"vs":90,"activity":"idle","play":"OFF","sm":10,"sp":60,"today":2,"sched":"ON","auto":"ON","next":1792771200}` (retenu) : positions en degrés, vitesses maximales en °/s ; `activity` comme dans `/ws` (`playing` pendant une session de jeu) ; `play` vaut `ON` tant qu'une session de jeu tourne ; `sm` est la durée de session en minutes ; `today` les sessions de jeu lancées aujourd'hui, `null` tant que l'horloge du robot n'est pas réglée ; `sched` et `auto` les interrupteurs Programmation et Sessions automatiques ; `next` la prochaine session de jeu en secondes depuis 1970 UTC, `null` si elle est inconnue |
| `<base>/stow/set` | → robot | `PRESS` |
| `<base>/horizontal/position/set`, `<base>/vertical/position/set` | → robot | Un nombre de degrés. L'axe s'y déplace à la vitesse du pilotage manuel, ramené dans les limites de course. |
| `<base>/horizontal/max_speed/set`, `<base>/vertical/max_speed/set` | → robot | Un nombre de °/s. Validé comme la valeur des Réglages. |
| `<base>/play_session/set` | → robot | `ON` lance une session de jeu pour la durée de session, `OFF` l'arrête (rangement). Un lancement refusé (pas calibré, occupé) est enregistré dans le journal des sessions de jeu et l'état est republié avec `play` toujours à `OFF`. |
| `<base>/play_session/event` | robot → | `{"event_type":"refused","source":"home_assistant_mqtt","reason":"busy"}` (non retenu), un par nouvel événement du journal des sessions de jeu, pour l'entité événement Play session. `event_type` et `reason` comme `what` et `reason` dans [`GET /api/journal`](#journal-des-sessions-de-jeu) ; `reason` est toujours là, `null` s'il n'y en a pas. |
| `<base>/schedule/set`, `<base>/automatic_sessions/set` | → robot | `ON` / `OFF` : les interrupteurs Programmation et Sessions automatiques. Sans code PIN, comme les autres commandes MQTT. |
| `<base>/session_duration/set` | → robot | Des minutes entières, de 1 à 60. Enregistrée dès que le robot est au repos ; les autres valeurs sont ignorées. |
| `<base>/play_session/remaining` | robot → | Le temps restant de la session de jeu en secondes entières, `0` quand aucune session ne tourne (retenu). Envoyé quand une session commence ou se termine, quand sa fin bouge (une nouvelle session lancée pendant une autre), à la connexion et quand Home Assistant revient en ligne (`online` sur `homeassistant/status`, auquel le robot s'abonne) ; pas toutes les secondes. Le modèle du capteur de fin de session de jeu l'ajoute à l'heure de Home Assistant : le robot n'a pas d'horloge à lui. |
| `<base>/update` | robot → | `{"installed_version":"0.2.0-beta.3","latest_version":"0.2.0-beta.4","release_url":"https://…","title":"CatWandConnect firmware"}` (retenu), pour l'entité de mise à jour Firmware. `latest_version` est celle indiquée par `POST /api/update/available` si elle est plus récente que la version installée, sinon la version installée (à jour, sans `release_url`). Il n'y a pas de commande d'installation : le robot ne peut pas télécharger. |
| `homeassistant/<component>/catwandconnect_<mac>/<object>/config` | robot → | Messages de découverte (retenus) pour le bouton Ranger, les cinq nombres, le capteur d'activité, l'interrupteur de session de jeu, l'entité de mise à jour Firmware, le capteur de fin de session de jeu (`device_class: timestamp`), l'entité événement Play session, le capteur Sessions today, les interrupteurs Schedule et Automatic sessions et le capteur Next Play session (`device_class: timestamp`). |

Les commandes passent par le Robot core comme le pilotage manuel : les limites de course, les limites de vitesse et les priorités s'appliquent, et le rangement passe avant tout.
