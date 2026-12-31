// Original Modula U+F8A2 outline. Font data licensed under OFL 1.1.
const ot = require(process.argv[2] + '/node_modules/opentype.js');
const p = new ot.Path();
// Bent return with a square elbow and a triangular head, y upwards.
p.moveTo(0, 184);
for (const [x,y] of [[181,337],[181,228],[414,228],[414,350],[512,350],[512,140],[181,140],[181,32]]) p.lineTo(x,y);
p.close();
const font = new ot.Font({familyName:'Modula Return',styleName:'Regular',unitsPerEm:512,
  ascender:448,descender:-64,glyphs:[
    new ot.Glyph({name:'.notdef',advanceWidth:512,path:new ot.Path()}),
    new ot.Glyph({name:'return',unicode:0xf8a2,advanceWidth:515,path:p})
  ]});
require('fs').writeFileSync('return.otf',Buffer.from(font.toArrayBuffer()));
