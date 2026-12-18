"""Fast smoke tests: python -m pytest -q"""
import numpy as np
import torch

from curverecon import methods as M
from curverecon.data import (inside, random_open_curve, random_scene,
                             random_self_intersecting_curve, random_training_sample, sample_scene)
from curverecon.decode import extract_curves
from curverecon.features import EDGE_FEATS, NODE_FEATS, build_graph
from curverecon.geometry import arclength_resample, edges_to_polylines, gt_edges
from curverecon.metrics import evaluate
from curverecon.models import OGDGN, OccNet
from curverecon.train import compute_loss, field_queries, occupancy_queries


def circle(n=200, r=0.35):
    t = np.linspace(0, 2 * np.pi, n, endpoint=False)
    return np.c_[r * np.cos(t), r * np.sin(t)]


def dense_sample(n=150, seed=0):
    return sample_scene([circle(800)], np.random.default_rng(seed), n)


def test_edges_to_polylines_cycle_and_path():
    paths, closed = edges_to_polylines(np.array([[0, 1], [1, 2], [2, 0], [3, 4], [4, 5]]), 6)
    assert sorted(closed) == [False, True]
    assert sorted(len(p) for p in paths) == [3, 3]


def test_crust_recovers_dense_circle():
    s = dense_sample()
    r = evaluate(M.crust(s['P']), s)
    assert r['edge_f1'] > 0.99 and r['topo_correct'] == 1.0 and r['iou'] > 0.97


def test_oracle_is_perfect():
    s = dense_sample()
    r = evaluate(M.gt_recon(s), s)
    assert r['edge_f1'] == 1.0 and r['exact'] == 1.0 and r['chamfer'] < 2e-3


def test_classical_methods_run():
    s = dense_sample()
    for f in (M.nn_crust, M.beta_skeleton, M.gabriel, M.alpha_shape):
        r = evaluate(f(s['P']), s)
        assert r['edge_f1'] > 0.9, f.__name__


def test_graph_features_and_labels():
    s = random_training_sample(np.random.default_rng(3))
    g = build_graph(s['P'], s)
    assert g['node_feat'].shape == (len(s['P']), len(NODE_FEATS))
    assert g['edge_feat'].shape == (len(g['edges']), len(EDGE_FEATS))
    assert np.isfinite(g['edge_feat']).all() and np.isfinite(g['node_feat']).all()
    assert 0 < g['edge_y'].sum() <= g['n_gt_edges']


def test_decoder_with_perfect_probabilities():
    s = dense_sample()
    g = build_graph(s['P'], s)
    E = extract_curves(s['P'], g['edges'], g['edge_y'] * 0.98 + 0.01)
    r = evaluate(M.recon_from_edges(s['P'], E), s)
    assert r['edge_f1'] == 1.0 and r['topo_correct'] == 1.0


def test_decoder_repairs_a_gap():
    s = dense_sample()
    g = build_graph(s['P'], s)
    prob = g['edge_y'] * 0.98 + 0.01
    prob[np.flatnonzero(g['edge_y'])[:3]] = 0.2   # three weak true edges -> fixed by phase 2
    E = extract_curves(s['P'], g['edges'], prob)
    assert evaluate(M.recon_from_edges(s['P'], E), s)['topo_correct'] == 1.0


def test_models_forward_backward():
    rng = np.random.default_rng(0)
    graphs, qs = [], []
    for _ in range(2):
        s = random_training_sample(rng)
        graphs.append(build_graph(s['P'], s)); qs.append(occupancy_queries(s['curves'], rng, 64))
    b = M.to_batch(graphs, 'cpu', with_targets=True, queries=qs)
    for model in (OGDGN(grid=32, hidden=32, mp_layers=2), OccNet(grid=32, hidden=32),
                  OGDGN(grid=32, hidden=32, use_grid=False, use_field=False, use_offset=False)):
        out = model(b)
        loss = sum(v.float().mean() for k, v in out.items() if k != 'fmap' and v is not None)
        loss.backward()
        if 'edge' in out:
            assert out['edge'].shape == (len(b['edges']),)


def test_gt_edges_counts():
    par = np.r_[np.linspace(0, 1, 10, endpoint=False), np.linspace(0, 1, 5, endpoint=False), 0]
    cid = np.r_[np.zeros(10, int), np.ones(5, int), -1]
    assert len(gt_edges(par, cid)) == 15


def test_resample_length():
    G = arclength_resample(circle(50), 100)
    assert G.shape == (100, 2)


def test_open_curve_generation_and_gt_edges():
    rng = np.random.default_rng(7)
    G = random_open_curve(rng)
    s = sample_scene([G], rng, 60, closed=[False])
    g = build_graph(s['P'], s)
    assert s['closed'] == [False]
    assert g['n_gt_edges'] == len(s['P']) - 1
    Q = np.zeros((16, 2))
    assert not inside(s['curves'], Q, closed=s['closed']).any()


def test_multiply_connected_scene():
    rng = np.random.default_rng(11)
    curves, closed = random_scene(rng, p_two=0.0, p_hole=0.0, p_multi_conn=1.0, p_open=0.0, p_self_intersect=0.0)
    assert len(curves) >= 3 and all(closed)
    s = sample_scene(curves, rng, 200, closed=closed)
    g = build_graph(s['P'], s)
    assert g['n_gt_edges'] == len(s['P'])


def test_self_intersecting_and_mixed_training_samples():
    from shapely.geometry import LinearRing, LineString
    rng = np.random.default_rng(13)
    G, is_closed = random_self_intersecting_curve(rng)
    geom = LinearRing(G) if is_closed else LineString(G)
    assert not geom.is_simple
    for mode_cfg in (
        dict(p_two=0.0, p_hole=0.0, p_multi_conn=0.0, p_open=1.0, p_self_intersect=0.0),
        dict(p_two=0.0, p_hole=0.0, p_multi_conn=1.0, p_open=0.0, p_self_intersect=0.0),
        dict(p_two=0.0, p_hole=0.0, p_multi_conn=0.0, p_open=0.0, p_self_intersect=1.0),
    ):
        s = random_training_sample(rng, mode_cfg)
        g = build_graph(s['P'], s)
        q = occupancy_queries(s['curves'], rng, 64, closed=s['closed'])
        assert g['node_feat'].shape == (len(s['P']), len(NODE_FEATS))
        assert g['edge_feat'].shape == (len(g['edges']), len(EDGE_FEATS))
        assert q[0].shape == (64, 2) and q[1].shape == (64,)


def test_extended_ogdgn_forward_backward_and_loss():
    rng = np.random.default_rng(21)
    graphs, qs = [], []
    for p_open in (0.0, 1.0):
        s = random_training_sample(rng, dict(p_two=0.0, p_hole=0.0, p_multi_conn=0.0,
                                             p_open=p_open, p_self_intersect=0.0))
        graphs.append(build_graph(s['P'], s))
        qs.append(field_queries(s['curves'], rng, 64, closed=s['closed']))
    b = M.to_batch(graphs, 'cpu', with_targets=True, queries=qs)
    model = OGDGN(grid=32, hidden=32, mp_layers=2, use_prox=True, use_deg=True)
    out = model(b)
    assert 'prox' in out and 'node_deg' in out
    loss, logs = compute_loss('ogdgn', out, b, dict(occ=1.0, prox=1.0, deg=0.2))
    loss.backward()
    assert 'prox' in logs and 'deg' in logs and 'occ' in logs


def test_decoder_open_and_nonmanifold():
    # Open U-shape: endpoints must stay open when node_deg marks them as 1
    P = np.array([[0.0, 0.0], [0.0, 0.2], [0.2, 0.2], [0.2, 0.0],
                  [0.05, 0.0], [0.15, 0.0], [0.0, 0.1], [0.2, 0.1]])[:4]
    edges = np.array([[0, 1], [1, 2], [2, 3], [0, 3]])
    prob = np.array([0.95, 0.95, 0.95, 0.05])
    node_deg = np.array([1, 2, 2, 1])
    E = extract_curves(P, edges, prob, node_deg=node_deg, allow_open=True, min_component=3)
    assert len(E) == 3

    # Cross (+) junction: center vertex 0 has degree 4
    Pc = np.array([[0.0, 0.0], [-0.1, 0.0], [0.1, 0.0], [0.0, -0.1], [0.0, 0.1]])
    ec = np.array([[0, 1], [0, 2], [0, 3], [0, 4]])
    pc = np.array([0.95, 0.95, 0.95, 0.95])
    Ec = extract_curves(Pc, ec, pc, node_deg=np.array([3, 1, 1, 1, 1]),
                        allow_open=True, allow_nonmanifold=True, min_component=2)
    assert len(Ec) == 4


torch.set_num_threads(2)
