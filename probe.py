import json,re,urllib.parse,urllib.request
def get(title):
    u="https://en.wikipedia.org/w/api.php?"+urllib.parse.urlencode(dict(action="parse",page=title,prop="wikitext",format="json",formatversion=2,redirects=1))
    r=urllib.request.Request(u,headers={"User-Agent":"eink-pages/1.0 (https://github.com/pkparker123/eink-pages)"})
    try: return json.load(urllib.request.urlopen(r,timeout=30))
    except Exception as e: return {"error":str(e)}
c=get("2027 UCI World Tour"); t=c.get("parse",{}).get("wikitext","")
print("CAL",c.get("error"),len(t)); print(t[t.find("==Events"):][:9000] if "==Events" in t else t[:9000])
for n in ["2027 Tour Down Under","2027 UAE Tour","2027 Paris–Nice","2027 Tirreno–Adriatico","2027 Volta a Catalunya","2027 Tour of the Basque Country","2027 Tour de Romandie","2027 Giro d'Italia","2027 Tour de France","2027 Vuelta a España","2026 Tour Down Under","2026 UAE Tour","2026 Giro d'Italia","2026 Tour de Pologne","2026 Paris–Nice"]:
    d=get(n);w=d.get("parse",{}).get("wikitext","");print("\n#####",n,d.get("error"),len(w))
    i=w.lower().find("stage characteristics"); i=i if i>=0 else w.lower().find("== route"); i=i if i>=0 else w.lower().find("==route")
    print(w[i:i+(3300 if "2027" in n else 1800)] if i>=0 else "no route section")
