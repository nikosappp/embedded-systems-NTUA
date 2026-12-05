import re, csv, os
import matplotlib, matplotlib.ticker
matplotlib.use("Agg")
import matplotlib.pyplot as plt
R = "../../results"
DESIGNS = [("Baseline","q1A"),("iii","q1Ciii"),("iv","q1Civ"),("v","q1Cv"),("vi","q1Cvi"),("vii","q1Cvii"),("viii","q1Cviii")]
def parse(tag):
    t = open(f"{R}/{tag}_calcDistancesHW_csynth.rpt", encoding="utf-8").read()
    lat = t[t.index("+ Latency:"):]
    m = re.search(r"\|\s*(\d+)\|\s*(\d+)\|\s*[\d.]+ \w+\|", lat)
    cycles = int(m.group(2))                      # max latency
    m = re.search(r"^\|Total\s*\|\s*(\d+)\|\s*(\d+)\|\s*(\d+)\|\s*(\d+)\|", t, re.M)
    bram, dsp, ff, lut = map(int, m.groups())
    return cycles, bram, dsp, ff, lut
D = [(n,)+parse(t) for n,t in DESIGNS]
AX = [("BRAM_18K",2,"BRAM_18K blocks"),("DSP",3,"DSP slices"),("FF",4,"Flip-flops"),("LUT",5,"LUTs")]
def front(k):
    return [d for d in D if not any(o is not d and o[1]<=d[1] and o[k]<=d[k] and (o[1]<d[1] or o[k]<d[k]) for o in D)]
with open("pareto_data.csv","w",newline="",encoding="utf-8") as f:
    w=csv.writer(f); w.writerow(["design","cycles","BRAM","DSP","FF","LUT"]+[f"pareto_{a}" for a,_,_ in AX])
    fr={a:{d[0] for d in front(k)} for a,k,_ in AX}
    for d in D: w.writerow(list(d)+[d[0] in fr[a] for a,_,_ in AX])
for a,k,_ in AX: print(a,sorted(fr[a]))

plt.rcParams.update({"font.family":"DejaVu Sans","font.size":9,"axes.edgecolor":"#444","axes.linewidth":.8})
BL, GR = "#1f4e8c", "#9aa0a6"
OFF = {  # label offsets (points) per panel
 "BRAM_18K":{"Baseline":(0,9),"iii":(10,-13),"iv":None,"v":(-8,-13),"vi":None,"vii":(-8,9),"viii":(8,9)},
 "DSP":{"Baseline":(0,9),"iii":(0,-15),"iv":(8,3),"v":(8,3),"vi":(8,-11),"vii":(0,9),"viii":(0,-15)},
 "FF":{"Baseline":(0,9),"iii":(0,-15),"iv":(8,-3),"v":(8,3),"vi":(8,-11),"vii":(0,9),"viii":(0,-15)},
 "LUT":{"Baseline":(0,9),"iii":(0,-15),"iv":(8,-3),"v":(8,3),"vi":(8,-11),"vii":(0,9),"viii":(0,-15)},
}
fig, axs = plt.subplots(2,2,figsize=(10,7.2))
for ax,(name,k,ylab) in zip(axs.flat,AX):
    fp = sorted(front(k), key=lambda d:d[1]); names={d[0] for d in fp}
    ax.step([d[1] for d in fp],[d[k] for d in fp],where="post",color=BL,lw=1.2,ls="--",zorder=1)
    for d in D:
        if d[0] in names: ax.scatter(d[1],d[k],s=46,color=BL,edgecolor="white",linewidth=1,zorder=3)
        else: ax.scatter(d[1],d[k],s=46,facecolor="white",edgecolor=GR,linewidth=1.4,zorder=3)
        off=OFF[name][d[0]]
        if off is None: continue
        txt={"BRAM_18K":{"iii":"iii, iv","v":"v, vi"}}.get(name,{}).get(d[0],d[0])
        ax.annotate(txt,(d[1],d[k]),textcoords="offset points",xytext=off,fontsize=8.5,
                    ha="center" if off[0]==0 else ("right" if off[0]<0 else "left"),va="center" if off[0]!=0 else "bottom",color="#222")
    ax.set_xscale("log"); ax.set_xlabel("Latency (clock cycles)"); ax.set_ylabel(ylab)
    ax.set_title(f"{name} vs. latency",fontsize=10.5,loc="left",fontweight="bold")
    ax.grid(True,color="#e6e6e6",lw=.7); ax.set_axisbelow(True)
    for s in ("top","right"): ax.spines[s].set_visible(False)
    lo,hi = min(d[k] for d in D), max(d[k] for d in D); pad=(hi-lo)*0.18
    ax.set_ylim(lo-pad, hi+pad)
    ax.margins(x=0.08)
    if name!="BRAM_18K": ax.yaxis.set_major_formatter(matplotlib.ticker.FuncFormatter(lambda v,_: f"{int(v):,}"))
h=[plt.Line2D([],[],marker="o",ls="--",color=BL,markeredgecolor="white",label="Pareto-optimal"),
   plt.Line2D([],[],marker="o",ls="",markerfacecolor="white",markeredgecolor=GR,markeredgewidth=1.4,label="Not Pareto-optimal")]
fig.legend(handles=h,loc="lower center",ncol=2,frameon=False)
fig.tight_layout(rect=(0,0.05,1,1)); fig.savefig("../../report/pareto.png",dpi=220)
