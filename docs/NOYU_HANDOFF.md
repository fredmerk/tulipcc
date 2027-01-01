# NO-YU ? Bilan du prototype privé

NOYU-001 ([#41](https://github.com/fredmerk/tulipcc/issues/41)) a produit un premier synthétiseur ambient indépendant pour Modula. Le prototype Windows v6 est disponible dans le simulateur local de Fred. La présente branche transmet le bilan de travail. Le code du prototype se trouve sur la branche locale `instrument/noyu`, au commit `bdca32aa0f5823888eca2d6827d3384c0cf0f874`. La référence de l'hôte Modular est `ed5a7bb083225c6ac91b2d0bd37beaa27fcbf4b4`.

## Résultat musical et interface

- Six voix avec des couches AMY, trois sons d'usine (Dream, Silver Air et Afterglow), huit commandes et matrice XY assignable. MIDI Learn s'appuie sur le service commun.
- Après les écoutes de Fred, les trois sons ont été davantage différenciés. Les harmoniques du Pulse ont été adoucies et un passe-bas a été appliqué à la couche FM.
- YANCHA dose un feedback FM par voix. Deux modulations imbriquées créent des creux de gain dans cette couche autour de 2 Hz pendant que le son direct continue. Fred a validé à l'oreille le caractère naturel de cette version sonore (v5). La v6 reprend ce même son.
- La v6 adapte le parcours de presets de NOJU. Navigation, recherche par nom ou numéro, retour au son sauvegardé, noms de 12 caractères, slots utilisateur 065–128 et confirmation avant écrasement. Les anciennes valeurs et affectations MIDI restent lisibles sous Windows.

## Preuves et périmètre

Le premier prototype jouable a pris environ 3 min 40 s dans la session de développement. La première note PCM, dans le banc Windows, est arrivée après environ 2 min 50 s. Ces durées n'incluent ni les recherches antérieures du laboratoire ni les cycles d'écoute et de finition qui ont suivi. Aucune durée totale précise n'a été relevée pour ces cycles.

Les essais Windows ont couvert le chargement indépendant, la polyphonie PCM à six voix, la matrice XY, MIDI Learn, PANIC, le remplacement du module, l'aller-retour avec NOJU, les presets nommés et la reprise des anciens sons et sessions. Le paquet R11 a compilé hors ligne. Les essais matériels R11 restent à programmer sur autorisation. L'écoute de Fred valide le son v5, et les presets v6 ont été vérifiés par le banc Windows.

Bilan de modularité — zéro fichier modifié hors du répertoire de l'instrument, zéro reconstruction de l'hôte et zéro flash. AMY et le SDK sont restés intacts. Le feedback stéréo entre accords, Freeze et les coupures aléatoires temporisées restent des pistes. Leur version exacte demande un accès au flux audio ou un service de gain temporisé que le SDK actuel n'expose pas.

L'intervention de prototypage est terminée. #41 reste ouverte pour les étapes d'intégration et de qualification ultérieures.
