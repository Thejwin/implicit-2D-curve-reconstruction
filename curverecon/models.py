"""Neural models.

OccNet  - baseline: the notebook's convolutional occupancy network (PointNet -> grid -> UNet -> implicit MLP).
OGDGN   - proposed: Occupancy-Guided Delaunay Graph Network. Classifies Delaunay edges as curve / non-curve
          using (i) hand-crafted geometric cues, (ii) a jointly learned occupancy field probed across each
          edge, and (iii) message passing on the Delaunay graph. Also predicts per-point denoising offsets
          and an outlier score.

All tensors use a flattened "graph batch": points of all samples are concatenated with a `batch` index,
so samples may have different numbers of points/edges without padding.
"""
from __future__ import annotations

import math

import torch
import torch.nn as nn
import torch.nn.functional as F

from .features import CLASSICAL_EDGE_IDX, EDGE_FEATS, NODE_FEATS


def mlp(dims, norm=True, last_act=False):
    layers = []
    for i in range(len(dims) - 1):
        layers.append(nn.Linear(dims[i], dims[i + 1]))
        if i < len(dims) - 2 or last_act:
            if norm:
                layers.append(nn.LayerNorm(dims[i + 1]))
            layers.append(nn.ReLU(inplace=True))
    return nn.Sequential(*layers)


class FourierFeatures(nn.Module):
    def __init__(self, L=6):
        super().__init__()
        self.register_buffer('freq', (2.0 ** torch.arange(L)) * math.pi)
        self.dim = 2 + 4 * L

    def forward(self, q):
        a = q[..., None] * self.freq
        return torch.cat([q, torch.sin(a).flatten(-2), torch.cos(a).flatten(-2)], -1)


def _block(i, o):
    return nn.Sequential(nn.Conv2d(i, o, 3, padding=1), nn.GroupNorm(8, o), nn.ReLU(inplace=True),
                         nn.Conv2d(o, o, 3, padding=1), nn.GroupNorm(8, o), nn.ReLU(inplace=True))


class UNet(nn.Module):
    def __init__(self, cin, c=32, cout=32):
        super().__init__()
        self.e1, self.e2, self.e3, self.e4 = _block(cin, c), _block(c, 2 * c), _block(2 * c, 4 * c), _block(4 * c, 4 * c)
        self.d3, self.d2, self.d1 = _block(8 * c, 2 * c), _block(4 * c, c), _block(2 * c, cout)

    def forward(self, x):
        up = lambda t: F.interpolate(t, scale_factor=2, mode='bilinear', align_corners=False)
        x1 = self.e1(x)
        x2 = self.e2(F.max_pool2d(x1, 2))
        x3 = self.e3(F.max_pool2d(x2, 2))
        x4 = self.e4(F.max_pool2d(x3, 2))
        y = self.d3(torch.cat([up(x4), x3], 1))
        y = self.d2(torch.cat([up(y), x2], 1))
        return self.d1(torch.cat([up(y), x1], 1))


def sample_grid(fmap: torch.Tensor, xy: torch.Tensor, batch: torch.Tensor) -> torch.Tensor:
    """Bilinear lookup of fmap (B,C,G,G) at points xy (M,2) in [-0.5,0.5]^2 belonging to sample `batch`."""
    B, C, G, _ = fmap.shape
    flat = fmap.permute(0, 2, 3, 1).reshape(B * G * G, C)
    u = ((xy + 0.5) * G - 0.5).clamp(0, G - 1)
    x0, y0 = u[:, 0].floor().long().clamp(0, G - 1), u[:, 1].floor().long().clamp(0, G - 1)
    x1, y1 = (x0 + 1).clamp(max=G - 1), (y0 + 1).clamp(max=G - 1)
    wx, wy = (u[:, 0] - x0)[:, None], (u[:, 1] - y0)[:, None]
    base = batch * G * G
    f = lambda yy, xx: flat[base + yy * G + xx]
    return (f(y0, x0) * (1 - wx) * (1 - wy) + f(y0, x1) * wx * (1 - wy)
            + f(y1, x0) * (1 - wx) * wy + f(y1, x1) * wx * wy)


class GridEncoder(nn.Module):
    """Local PointNet features max-pooled into a GxG grid, then a UNet for global context."""

    def __init__(self, grid=64, c_pt=64, c_feat=32, c_unet=32):
        super().__init__()
        self.grid = grid
        self.pt_mlp = nn.Sequential(nn.Linear(4, 32), nn.ReLU(), nn.Linear(32, c_pt), nn.ReLU())
        self.unet = UNet(c_pt + 1, c_unet, c_feat)
        self.c_feat = c_feat

    def forward(self, P, batch, B):
        G = self.grid
        u = (P + 0.5) * G
        ij = u.floor().clamp(0, G - 1)
        h = self.pt_mlp(torch.cat([P, u - ij - 0.5], -1))
        cell = batch * G * G + (ij[:, 1] * G + ij[:, 0]).long()
        C = h.shape[1]
        grid = h.new_zeros(B * G * G, C).scatter_reduce(0, cell[:, None].expand(-1, C), h, 'amax',
                                                        include_self=False)
        cnt = h.new_zeros(B * G * G).index_add(0, cell, torch.ones_like(cell, dtype=h.dtype))
        feat = torch.cat([grid, torch.log1p(cnt)[:, None]], 1).view(B, G, G, C + 1).permute(0, 3, 1, 2)
        return self.unet(feat.contiguous())


class OccNet(nn.Module):
    """Baseline (= the notebook's CurveNet): inside/outside occupancy, curve = 0.5 level set."""

    def __init__(self, grid=64, c_pt=64, c_feat=32, hidden=128, fourier=6, **_):
        super().__init__()
        self.enc = GridEncoder(grid, c_pt, c_feat)
        self.ff = FourierFeatures(fourier)
        self.dec = mlp([c_feat + self.ff.dim, hidden, hidden, hidden, hidden, 1], norm=False)

    def encode(self, P, batch, B):
        return self.enc(P, batch, B)

    def occ_logits(self, fmap, Q, q_batch):
        return self.dec(torch.cat([sample_grid(fmap, Q, q_batch), self.ff(Q)], -1)).squeeze(-1)

    def forward(self, b):
        fmap = self.encode(b['P'], b['batch'], b['B'])
        return {'occ': self.occ_logits(fmap, b['Q'], b['q_batch']), 'fmap': fmap}


class OGDGN(nn.Module):
    """Proposed: Occupancy-Guided Delaunay Graph Network."""

    def __init__(self, grid=64, c_pt=64, c_feat=32, hidden=128, fourier=6, mp_layers=4,
                 use_grid=True, use_field=True, use_classical=True, use_offset=True, field_delta=1.5,
                 use_prox=False, use_deg=False, **_):
        super().__init__()
        self.use_grid, self.use_field, self.use_classical, self.use_offset = use_grid, use_field, use_classical, use_offset
        self.use_prox, self.use_deg = use_prox, use_deg
        self.field_delta = field_delta / grid
        if use_grid or use_field or use_prox:
            self.occ = OccNet(grid, c_pt, c_feat, hidden, fourier)
        if use_prox:
            self.prox_dec = mlp([c_feat + self.occ.ff.dim, hidden, hidden, hidden, 1], norm=False)
        cf = c_feat if use_grid else 0
        H = hidden
        field_dim = (5 if use_field else 0) + (4 if (use_field and use_prox) else 0)
        self.node_in = mlp([len(NODE_FEATS) + cf, H, H], last_act=True)
        self.edge_in = mlp([len(EDGE_FEATS) + field_dim + cf, H, H], last_act=True)
        self.phi_e = nn.ModuleList([mlp([3 * H, H, H]) for _ in range(mp_layers)])
        self.phi_h = nn.ModuleList([mlp([3 * H, H, H]) for _ in range(mp_layers)])
        self.head_e = mlp([2 * H, H, 1])
        self.head_n = mlp([H, H // 2, 1])
        self.head_o = mlp([H, H // 2, 2])
        if use_deg:
            self.head_deg = mlp([H, H // 2, 4])
        mask = torch.ones(len(EDGE_FEATS))
        if not use_classical:
            mask[CLASSICAL_EDGE_IDX] = 0
        self.register_buffer('edge_feat_mask', mask)

    def _prox_logits(self, fmap, Q, q_batch):
        return self.prox_dec(torch.cat([sample_grid(fmap, Q, q_batch), self.occ.ff(Q)], -1)).squeeze(-1)

    def forward(self, b):
        P, batch, B, E = b['P'], b['batch'], b['B'], b['edges']
        out = {}
        fmap = None
        if self.use_grid or self.use_field or self.use_prox:
            fmap = self.occ.encode(P, batch, B)
            if 'Q' in b:
                out['occ'] = self.occ.occ_logits(fmap, b['Q'], b['q_batch'])
                if self.use_prox:
                    out['prox'] = self._prox_logits(fmap, b['Q'], b['q_batch'])
        a, c = E[:, 0], E[:, 1]
        eb = batch[a]
        node_parts = [b['node_feat']]
        if self.use_grid:
            node_parts.append(sample_grid(fmap, P, batch))
        h = self.node_in(torch.cat(node_parts, -1))

        edge_parts = [b['edge_feat'] * self.edge_feat_mask]
        mid = (P[a] + P[c]) / 2
        if self.use_field:
            t = P[c] - P[a]
            t = t / t.norm(dim=1, keepdim=True).clamp_min(1e-9)
            nrm = torch.stack([-t[:, 1], t[:, 0]], 1) * self.field_delta
            probe = torch.cat([mid + nrm, mid - nrm, mid], 0)
            pb = eb.repeat(3)
            o = torch.sigmoid(self.occ.occ_logits(fmap, probe, pb)).view(3, -1).T
            hi, lo = torch.maximum(o[:, 0], o[:, 1]), torch.minimum(o[:, 0], o[:, 1])
            # a curve edge separates inside from outside: hi ~ 1, lo ~ 0, mid ~ 0.5
            edge_parts.append(torch.stack([hi, lo, hi - lo, o[:, 2], (o[:, 2] - 0.5).abs()], 1))
            if self.use_prox:
                pr = torch.sigmoid(self._prox_logits(fmap, probe, pb)).view(3, -1).T
                p_hi = torch.maximum(pr[:, 0], pr[:, 1])
                p_lo = torch.minimum(pr[:, 0], pr[:, 1])
                # curve-proximity ridge: high at mid, lower off-curve along the normal
                edge_parts.append(torch.stack([pr[:, 2], p_hi, p_lo, pr[:, 2] - 0.5 * (p_hi + p_lo)], 1))
        if self.use_grid:
            edge_parts.append(sample_grid(fmap, mid, eb))
        e = self.edge_in(torch.cat(edge_parts, -1))

        N = len(P)
        idx = torch.cat([a, c])
        deg = torch.zeros(N, device=P.device).index_add_(0, idx, torch.ones_like(idx, dtype=P.dtype)).clamp_min(1)
        for phi_e, phi_h in zip(self.phi_e, self.phi_h):
            e = e + phi_e(torch.cat([h[a] + h[c], (h[a] - h[c]).abs(), e], -1))
            ee = torch.cat([e, e])
            mean = torch.zeros_like(h).index_add_(0, idx, ee) / deg[:, None]
            mx = torch.zeros_like(h).scatter_reduce(0, idx[:, None].expand(-1, h.shape[1]), ee, 'amax',
                                                    include_self=False)
            h = h + phi_h(torch.cat([h, mean, mx], -1))
        out['edge'] = self.head_e(torch.cat([e, h[a] + h[c]], -1)).squeeze(-1)
        out['node'] = self.head_n(h).squeeze(-1)
        if self.use_deg:
            out['node_deg'] = self.head_deg(h)
        if self.use_offset:
            out['offset'] = 0.05 * torch.tanh(self.head_o(h))
        out['fmap'] = fmap
        return out


def build_model(cfg: dict) -> nn.Module:
    kind = cfg.get('model', 'ogdgn')
    kw = {k: v for k, v in cfg.items() if k != 'model'}
    return {'ogdgn': OGDGN, 'occnet': OccNet}[kind](**kw)
