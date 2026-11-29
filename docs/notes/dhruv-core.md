# Dhruv: projection math and alpha blending

Pipeline (all CPU): project each Gaussian to a 2D ellipse → SH color → bin into 16×16 tiles and
depth-sort per tile → front-to-back blend, tiles in parallel (OpenMP). My part is steps 1 and 4.

## 3-minute talk
1. **What a splat is (30 s).** Mean $\mu$, scale $s$ (stored as log, `exp` on load), unit quaternion $q$,
   opacity (stored as logit, sigmoid on load), SH coefficients for view-dependent color (+0.5 offset).
2. **Covariance (30 s).** $\Sigma = R S S^\top R^\top$: an ellipsoid with axis lengths $s$, oriented by $R$, always valid.
3. **Projection (60 s).** Perspective is nonlinear, so linearize it at the center (EWA, Zwicker 2001):
   $\Sigma' = J W \Sigma W^\top J^\top$. Add 0.3 px² for anti-aliasing. Invert to get the conic; 3σ radius → tile box.
4. **Blending (45 s).** Per pixel, sorted near to far: accumulate $c_i\alpha_i T_i$, stop when $T < 10^{-4}$.
5. **Camera flip (15 s).** $F=\mathrm{diag}(1,-1,-1)$ maps our OpenGL camera onto the reference (COLMAP) convention.

## Report section

**3D Gaussian.** Density $G(x) = \exp\!\big(-\tfrac12 (x-\mu)^\top \Sigma^{-1} (x-\mu)\big)$ with
$$\Sigma = R S S^\top R^\top = M M^\top,\quad M = RS,\quad S = \mathrm{diag}(e^{\ell_1}, e^{\ell_2}, e^{\ell_3}).$$
For any $v$, $v^\top M M^\top v = \lVert M^\top v\rVert^2 \ge 0$, so $\Sigma$ is symmetric positive semi-definite by
construction. A raw 3×3 matrix could leave that set during optimization; $(s, q)$ cannot, and is easy to interpret.
Opacity is $o = \sigma(\text{logit})$; base color is $c = C_0 f_{dc} + \dots + 0.5$ (degree-0 constant $C_0 \approx 0.2821$).

**Camera convention.** Our camera is `glm::lookAt` (x right, y up, looking down $-z$). The reference CUDA code and
COLMAP scenes use x right, y down, z forward. In `projectGaussian`, with $V$ the view matrix:
$$F = \mathrm{diag}(1,-1,-1),\qquad t = F\,(V\mu),\qquad W = F\,\mathrm{mat3}(V)$$
so depth $t_z > 0$ and pixel $v$ grows downward; every reference formula then applies unchanged.
First cull: if $t_z < z_{near}$ the splat is dropped.
$\det F = +1$: it is a 180° rotation about x, not a mirror, so handedness is preserved.

**EWA projection.** The screen map $(x,y,z) \mapsto (f_x x/z + c_x,\ f_y y/z + c_y)$ is nonlinear, so a projected
Gaussian is not Gaussian. A first-order Taylor expansion at the center $t$ makes it locally affine, and an affine map
of a Gaussian is exactly Gaussian:
$$J = \begin{bmatrix} f_x/t_z & 0 & -f_x t_x/t_z^2 \\ 0 & f_y/t_z & -f_y t_y/t_z^2 \\ 0 & 0 & 0 \end{bmatrix},\qquad
\Sigma' = J W \Sigma W^\top J^\top \ (\text{top-left } 2\times2).$$
The error grows with splat size and toward the image edges. Before building $J$ we clamp
$t_x/t_z$ to $\pm 1.3\,\tfrac{W_{img}}{2f_x}$ and $t_y/t_z$ to $\pm 1.3\,\tfrac{H_{img}}{2f_y}$, i.e. $\pm 1.3\tan(\mathrm{fov}/2)$ per axis
(as in the reference), so far off-screen splats do not get exploding Jacobians. The clamped point is used only
for $J$; the pixel center uses the unclamped $t$. GLM is column-major (`m[col][row]`), so `covariance2D` places
the entries by column: `J[0][0]`$=f_x/z$, `J[1][1]`$=f_y/z$, `J[2][0]`$=-f_x x/z^2$, `J[2][1]`$=-f_y y/z^2$.
Then `T = J * W` and `cov = T * Sigma * transpose(T)`; `covariance3D` returns $M M^\top$ with $M = RS$.

**Low-pass filter.** With $\Sigma' = \begin{bmatrix} a & b \\ b & c \end{bmatrix}$ we set $a \mathrel{+}= 0.3,\ c \mathrel{+}= 0.3$.
This equals convolving with a screen-space Gaussian of variance 0.3 px², so every splat covers about a pixel
(anti-aliasing), and it pushes $\det = ac - b^2$ away from 0. Second cull: $\det \le 0$ (computed after the +0.3).

**Conic and radius.**
$$\Sigma'^{-1} = \frac{1}{\det}\begin{bmatrix} c & -b \\ -b & a \end{bmatrix},\qquad
\lambda_{1,2} = m \pm \sqrt{\max(0.1,\ m^2 - \det)},\quad m = \tfrac{a+c}{2},\qquad r = \lceil 3\sqrt{\lambda_1}\rceil.$$
The center is $u = (f_x t_x/t_z + W_{img}/2,\ f_y t_y/t_z + H_{img}/2)$. Third cull: the box $u \pm r$ lies fully
off-screen. Only after all three culls is the conic written, as `(c/det, -b/det, a/det)`. $r$ gives the square box
used for tile binning. At 3σ the weight is $e^{-4.5} \approx 1.1\%$ of peak, close to the $1/255$ alpha cutoff.

**Front-to-back blending.** For pixel center $p = (x+0.5,\ y+0.5)$ and splat center $u_i$, $d = p - u_i$:
$$\alpha_i = \min\!\big(0.99,\ o_i\, e^{-\frac12 d^\top \Sigma_i'^{-1} d}\big),\qquad
T_i = \prod_{j<i}(1-\alpha_j),\qquad C = \sum_i c_i\,\alpha_i\,T_i + T_{\text{final}}\cdot\text{bg}.$$
In `blendTile` the exponent is `power` $= -\tfrac12(a'd_x^2 + c'd_y^2) - b'd_xd_y$ with conic $(a',b',c')$; a splat is
skipped if `power > 0` (numerical guard) or $\alpha_i <$ `opt.minAlpha` ($1/255$). If $T(1-\alpha_i) <$
`opt.transmittanceStop` ($10^{-4}$) the loop breaks *before* adding splat $i$: everything behind is invisible.
The 0.99 clamp (from the reference) keeps $T$ from becoming exactly 0. Output is `color + T * opt.background`.
Tiles are independent, so OpenMP renders them in parallel with no shared writes.

## Likely professor questions
1. **When does the Jacobian approximation break?** It linearizes perspective at the center, so it is exact only
   at that point. Large splats, splats close to the camera, and splats near the frustum edge get skewed footprints;
   the ±1.3·tan(fov/2) clamp bounds the worst case for off-screen centers.
2. **Is sorting by center depth correct?** Only approximately. Each tile sorts by center depth, so intersecting or
   overlapping large splats can be composited in the wrong order, and the order can flip between frames (popping).
   Exact per-pixel ordering would need per-pixel sorting, which costs much more.
3. **Why add 0.3 and cull $\det \le 0$?** A tiny or edge-on splat can project to less than a pixel or to a degenerate
   (singular) ellipse; the 0.3 px² dilation is a pixel-sized low-pass filter that prevents aliasing and keeps the
   matrix invertible. Any remaining $\det \le 0$ cannot be inverted into a conic, so it is dropped.
