# LTC lookup tables

LTC lookup tables from three.js RectAreaLightTexturesLib, based on the
[work of Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt](https://github.com/selfshadow/ltc_code/).

Each file contains 64 by 64 RGBA pixels as little-endian IEEE half floats.
They use the same conversion as three.js's half-float lookup textures.
The renderer loads them automatically and converts byte order when necessary.

Regenerate with [generate.mjs](generate.mjs) and a three.js source checkout,
from the gthree repository root:

```sh
node gthree/ltc/generate.mjs three.js
```

See [LICENSE](LICENSE) for the upstream license.
