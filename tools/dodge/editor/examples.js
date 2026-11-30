// Made by tools/dodge/editor/build.py from tools/dodge/examples/*.json: not written by hand.
window.DODGE_EXAMPLES = [
 {
  "format": "spelunkomp-dodge-1",
  "name": "Aimed fans",
  "author": "spelunkomp",
  "life": 0,
  "look": {
   "shape": "circle",
   "size": 32,
   "colour": "#e04040"
  },
  "muzzles": [
   {
    "name": "middle",
    "x": 0,
    "y": 0
   }
  ],
  "phases": [
   {
    "name": "fans",
    "attacks": [
     {
      "aim": "fine",
      "angle": 0,
      "every": 12,
      "times": 6,
      "rest": 50,
      "ways": 5,
      "spread": 12,
      "kind": 0,
      "speed": 18
     }
    ]
   }
  ]
 },
 {
  "format": "spelunkomp-dodge-1",
  "name": "Breathing flower",
  "author": "spelunkomp",
  "life": 0,
  "look": {
   "shape": "circle",
   "size": 40,
   "colour": "#c8a0ff"
  },
  "muzzles": [
   {
    "x": 0,
    "y": 0
   }
  ],
  "phases": [
   {
    "name": "petals",
    "frames": 480,
    "attacks": [
     {
      "aim": "fine",
      "aimWhen": "round",
      "angle": 0,
      "every": 5,
      "times": 16,
      "rest": 40,
      "arms": 6,
      "ways": 3,
      "spread": "8 + tri(n, 6)",
      "kind": 33,
      "speed": "max(8, 26 - n)"
     }
    ]
   },
   {
    "name": "stems",
    "frames": 360,
    "attacks": [
     {
      "angle": "tri(t, 32) + 128",
      "every": 2,
      "ways": 2,
      "spread": 64,
      "kind": 15,
      "speed": 16
     },
     {
      "aim": "fine",
      "angle": 0,
      "every": 45,
      "layers": 5,
      "speedStep": 5,
      "kind": 5,
      "speed": 10,
      "start": 30
     }
    ]
   }
  ]
 },
 {
  "format": "spelunkomp-dodge-1",
  "name": "Random rain",
  "author": "spelunkomp",
  "life": 25000,
  "look": {
   "shape": "circle",
   "size": 24,
   "colour": "#9dff7a"
  },
  "muzzles": [
   {
    "x": 0,
    "y": 0
   }
  ],
  "phases": [
   {
    "name": "drizzle",
    "lifeBelow": 50,
    "attacks": [
     {
      "angle": 128,
      "random": 48,
      "randomStep": 4,
      "every": 2,
      "kind": 11,
      "speed": "rnd(10, 24)"
     }
    ]
   },
   {
    "name": "downpour",
    "attacks": [
     {
      "angle": 128,
      "random": 64,
      "every": 1,
      "ways": 2,
      "spread": 40,
      "kind": 12,
      "speed": "rnd(12, 30)",
      "twins": "pair"
     },
     {
      "aim": "fine",
      "track": 3,
      "angle": 0,
      "every": 10,
      "kind": 10,
      "speed": 16
     }
    ]
   }
  ]
 },
 {
  "format": "spelunkomp-dodge-1",
  "name": "Spiral arms",
  "author": "spelunkomp",
  "life": 0,
  "look": {
   "shape": "diamond",
   "size": 40,
   "colour": "#40a0ff"
  },
  "move": {
   "x": 40,
   "xPeriod": 300
  },
  "muzzles": [
   {
    "x": 0,
    "y": 0
   }
  ],
  "phases": [
   {
    "attacks": [
     {
      "angle": 0,
      "spin": 7,
      "every": 4,
      "arms": 4,
      "kind": 17,
      "speed": 14
     },
     {
      "angle": 0,
      "spin": -5,
      "every": 6,
      "arms": 3,
      "kind": 1,
      "speed": 20,
      "start": 60
     }
    ]
   }
  ]
 },
 {
  "format": "spelunkomp-dodge-1",
  "name": "Sweeping walls",
  "author": "spelunkomp",
  "life": 40000,
  "look": {
   "shape": "square",
   "size": 48,
   "colour": "#ffd34a"
  },
  "muzzles": [
   {
    "name": "left",
    "x": -40,
    "y": 8
   },
   {
    "name": "right",
    "x": 40,
    "y": 8
   },
   {
    "name": "orbit",
    "radius": 24,
    "turn": 48
   }
  ],
  "phases": [
   {
    "name": "walls",
    "frames": 600,
    "attacks": [
     {
      "muzzles": [
       0,
       1
      ],
      "angle": 128,
      "sweep": 40,
      "sweepStep": 3,
      "every": 3,
      "layers": 2,
      "speedStep": 6,
      "kind": 4,
      "speed": 16
     }
    ]
   },
   {
    "name": "rings",
    "frames": 0,
    "lifeBelow": 0,
    "attacks": [
     {
      "muzzles": [
       2
      ],
      "angle": "n * 9",
      "every": 20,
      "arms": 24,
      "kind": 18,
      "speed": "12 + n % 3 * 4"
     },
     {
      "aim": "coarse",
      "angle": 0,
      "every": 30,
      "ways": 3,
      "spread": 16,
      "twins": "speed",
      "kind": 24,
      "speed": 22
     }
    ]
   }
  ]
 }
];
