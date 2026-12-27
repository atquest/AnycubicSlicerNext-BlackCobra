# BlackCobra

Werkbranch voor een slicer met een duidelijkere interface voor de Anycubic Kobra S1 Max.

- **Basis:** OrcaSlicer 2.5.4 (commit `74449c731f`), met de volledige geschiedenis zodat latere OrcaSlicer-versies samengevoegd kunnen worden. De Anycubic-code op `main` en `develop` wordt niet gebruikt: die is zonder interne onderdelen van Anycubic niet te bouwen.
- **Cloudprinten:** via de losse plugin [OrcaCubic](https://github.com/cathome1/OrcaCubic). Dat is geen onderdeel van deze repository en gebruikt een onofficiële Anycubic-API.
- **Bouwen:** zoals OrcaSlicer, zie `AGENTS.md`.
- **GitHub Actions:** zet `[skip ci]` in de laatste commit van een push, tenzij een run bewust nodig is.
