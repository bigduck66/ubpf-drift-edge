import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from PIL import Image
matplotlib.rcParams["mathtext.fontset"] = "stix"
matplotlib.rcParams["font.family"] = "STIXGeneral"
F = {
 "f1": r"$r_t = y_t - \hat{y}_t = y_t - (a_0 x_t + b_0)$",
 "f2": r"$S^{+}_{t} = \max\left(0,\; S^{+}_{t-1} + r_t - k\right),\qquad S^{-}_{t} = \max\left(0,\; S^{-}_{t-1} - r_t - k\right)$",
 "f3": r"$m_t = m_{t-1} + \dfrac{r_t - m_{t-1}}{2^{k}}$",
 "f4": r"$y_t = a\,x_t + b + \varepsilon_t,\qquad \varepsilon_t \sim N(0,\,\sigma^2)$",
 "f5": r"$E_t = \max\left(0,\; E_{t-1} + |r_t| - \mu_0 - k_e\right),\qquad \mu_0 = \sigma\sqrt{\dfrac{2}{\pi}} \approx 0{,}40$",
 "f6": r"$\hat{\sigma} = \sqrt{\dfrac{\pi}{2}}\cdot \mathrm{MAE} \approx 1{,}2533\cdot \mathrm{MAE},\qquad \text{порог} = 3\hat{\sigma} \approx 3{,}76\cdot \mathrm{MAE}$",
}
for k, tex in F.items():
    fig = plt.figure(figsize=(0.01, 0.01))
    fig.text(0, 0, tex, fontsize=12)
    fig.savefig(k + ".png", dpi=300, bbox_inches="tight", pad_inches=0.02, transparent=False, facecolor="white")
    plt.close(fig)
    print(k, Image.open(k + ".png").size)
# Запуск: python3 make_formulas.py (из папки report/formulas)
