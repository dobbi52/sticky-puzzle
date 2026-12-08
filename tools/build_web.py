import base64, io, sys
from fontTools import subset
from fontTools.ttLib import TTFont
src = open('web/preview.src.html', encoding='utf-8').read()
chars = {c for c in src if ord(c) > 126} | {chr(c) for c in range(32,127)}
text = ''.join(sorted(chars))
faces = []
for fam, path in [('G11','Galmuri11.ttf'),('G11B','Galmuri11-Bold.ttf'),('G14','Galmuri14.ttf'),('G7','Galmuri7.ttf')]:
    f = TTFont('fonts/'+path)
    opts = subset.Options(); opts.flavor = 'woff2'; opts.layout_features = []
    s = subset.Subsetter(opts); s.populate(text=text); s.subset(f)
    buf = io.BytesIO(); f.flavor = 'woff2'; f.save(buf)
    b64 = base64.b64encode(buf.getvalue()).decode()
    faces.append(f"@font-face{{font-family:{fam};src:url(data:font/woff2;base64,{b64}) format('woff2');font-display:block}}")
    print(fam, len(buf.getvalue()))
out = src.replace('/*FONTS*/', '\n'.join(faces) + '\n/* Galmuri © Lee Minseo, SIL Open Font License 1.1 */')
open('web/index.html','w',encoding='utf-8').write(out)
print(len(out))
