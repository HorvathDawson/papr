"""Card art frames from the real PAPR STEP + stand-in filters, M12 pack, hose, half-mask.

python3 papr_card.py N k1 k2 ...   -> frames/f<k>.pkl  (t = k/(N-1): 0 assembled, 1 exploded)
"""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
import math, sys, pickle
sys.path.insert(0, HERE)
import cadquery as cq
import steploader
from OCP.HLRBRep import HLRBRep_Algo, HLRBRep_HLRToShape
from OCP.HLRAlgo import HLRAlgo_Projector
from OCP.gp import gp_Ax2, gp_Pnt, gp_Dir
from OCP.BRepAdaptor import BRepAdaptor_Curve
from OCP.GCPnts import GCPnts_QuasiUniformDeflection
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_EDGE, TopAbs_FACE
from OCP.TopoDS import TopoDS
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.BRep import BRep_Tool
from OCP.TopLoc import TopLoc_Location

STEP = HERE + "/step/papr.step"

# ---------------------------------------------------------------- camera: from the battery/hose end
def unit(v):
    n = math.sqrt(sum(c * c for c in v)); return tuple(c / n for c in v)
V = unit((-0.58, -0.72, 0.46))
X = unit((-V[1], V[0], 0.0))
Y = (V[1] * X[2] - V[2] * X[1], V[2] * X[0] - V[0] * X[2], V[0] * X[1] - V[1] * X[0])
proj = lambda p: (p[0] * X[0] + p[1] * X[1] + p[2] * X[2], p[0] * Y[0] + p[1] * Y[1] + p[2] * Y[2])


def W(shape):
    return cq.Workplane().add(shape)


def rbox(x, y, z, r):
    return cq.Workplane().box(x, y, z).edges("|Z").fillet(r)


def ellipsoid(a, b, c):
    s = cq.Solid.makeSphere(1.0, angleDegrees1=-90, angleDegrees2=90)
    return W(s.transformGeometry(cq.Matrix([[a, 0, 0, 0], [0, b, 0, 0], [0, 0, c, 0]])))


# ---------------------------------------------------------------- added parts
BOSSES = [(-53.3, 27.8), (45.7, -30.8)]
BOSS_TOP = 80.0
SOCKET = cq.Vector(-148.0, 93.5, 16.5)            # bayonet mouth
SOCKET_DIR = cq.Vector(-0.90, 0.43, 0.0).normalized()
M12_AXIS_Y, M12_AXIS_Z, M12_FACE_X = -6.3, 16.5, -240.0


def filter_cartridge():
    f = cq.Workplane().circle(45).extrude(38).edges(">Z").fillet(5)
    f = f.union(cq.Workplane().circle(24).extrude(40.5))
    f = f.cut(cq.Workplane().circle(16).extrude(3).translate((0, 0, 38.5)))
    for k in range(18):
        a = 2 * math.pi * k / 18
        f = f.union(cq.Workplane().box(4.5, 4.5, 26).translate((45 * math.cos(a), 45 * math.sin(a), 16)))
    return f


def m12_pack():
    # body hangs out of the receptacle along -X; stem inside the receptacle
    b = cq.Workplane().box(62, 76, 68).edges("|X").fillet(10).edges("<X").fillet(5)
    b = b.translate((-31, 0, 0))
    band = cq.Workplane().box(14, 79, 71).edges("|X").fillet(11).translate((-20, 0, 0))
    stem = cq.Workplane().box(40, 44, 40).edges("|X").fillet(8).translate((20, 0, 0))
    latch = cq.Workplane().box(18, 6, 14).translate((-12, 40, 4))
    latch2 = cq.Workplane().box(18, 6, 14).translate((-12, -40, 4))
    p = b.union(band).union(stem).union(latch).union(latch2)
    return p.translate((M12_FACE_X, M12_AXIS_Y, M12_AXIS_Z))


def m12_from_step():
    """Real M12 pack: stem (z 0-75, tip at z=0) points +X into the receptacle, overhang to -Y."""
    b = steploader.load(HERE + "/step/m12.step")[0][1]
    from OCP.gp import gp_Trsf
    from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform
    t = gp_Trsf()
    t.SetValues(0, 0, -1, -166.0, 0, -1, 0, M12_AXIS_Y - 0.7, -1, 0, 0, M12_AXIS_Z)
    return cq.Shape.cast(BRepBuilderAPI_Transform(b.wrapped, t, True).Shape())


def half_mask():
    """Generic elastomer half-mask facing -Y, inlet pointing -Z. Local origin = face centre."""
    cut_back = lambda y: cq.Workplane().box(400, 200, 400).translate((0, 100 + y, 0))
    # half-mask outline: wide at the chin, narrowing to the nose bridge
    outline = cq.Workplane("XZ").polyline([(-72, -95), (72, -95), (66, 8), (20, 80), (-20, 80), (-66, 8)]).close().extrude(-200).translate((0, -100, 0))
    face = ellipsoid(58, 48, 76).cut(ellipsoid(54, 44, 72)).cut(cut_back(6)).intersect(outline).solids()
    lip = ellipsoid(62, 52, 80).cut(ellipsoid(58, 48, 76)).intersect(cq.Workplane().box(400, 12, 400)).intersect(outline).solids()
    parts = face.vals() + lip.vals()
    # front exhalation valve housing
    valve = cq.Workplane("XZ").rect(34, 30).extrude(12).edges("|Y").fillet(9).translate((0, -40, -14))
    for k in range(4):
        valve = valve.cut(cq.Workplane().box(24, 4, 2.2).translate((0, -52, -24 + 5.5 * k)))
    parts += valve.vals()
    # cheek bayonet ports
    for sx in (-1, 1):
        d = cq.Vector(sx * 0.82, -0.57, 0.05).normalized()
        c = cq.Vector(sx * 40, -26, -6)
        parts += [cq.Solid.makeCylinder(19, 8, c, d), cq.Solid.makeCylinder(13, 12, c, d)]
    # bottom hose inlet
    parts += [cq.Solid.makeCylinder(15, 34, cq.Vector(0, -24, -54), cq.Vector(0, 0, -1)),
              cq.Solid.makeCylinder(19, 7, cq.Vector(0, -24, -88), cq.Vector(0, 0, 1))]
    # head harness
    for z1, z2 in ((30, 78), (-40, -58)):
        arc = cq.Edge.makeThreePointArc(cq.Vector(-55, 6, z1), cq.Vector(0, 85, z2), cq.Vector(55, 6, z1))
        prof = cq.Wire.makeCircle(3.0, arc.startPoint(), arc.tangentAt(0))
        parts.append(cq.Solid.sweep(prof, [], cq.Wire.assembleEdges([arc]), True))
    return parts, cq.Vector(0, -24, -88)


GROUND = -15.0


def headtop():
    """Generic face-shield PAPR headtop: long dome with an overhanging brow and a raised
    top panel; a wide band round its lower edge that turns down each side of the shield
    into a broad chin bar; clear raked shield; fabric face seal; rear harness and knob;
    air coupler at the back. Local: faces -Y, up +Z, sits on z=0.
    Returns (solids, glass, coupler_end, coupler_dir)."""
    E = ellipsoid
    box = lambda x0, x1, y0, y1, z0, z1: cq.Workplane().box(x1 - x0, y1 - y0, z1 - z0).translate(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    ell = lambda a, b, z0, z1, cy=0: cq.Workplane().ellipse(a, b).extrude(z1 - z0).translate((0, cy, z0))
    parts = []
    dome = E(100, 128, 82).translate((0, 0, 92)).intersect(box(-300, 300, -300, 300, 92, 400))
    parts += dome.solids().vals()
    panel = E(103, 131, 85).translate((0, 0, 92)).intersect(ell(46, 82, 130, 300, 14))
    parts += panel.solids().vals()
    # wide band round the dome's lower edge, open at the front for the shield
    band = ell(105, 133, 66, 94).cut(ell(98, 126, 65, 95)).intersect(box(-300, 300, -66, 300, 0, 400))
    parts += band.solids().vals()

    def strip(points, w, t):
        """Flat strip (w wide in the side plane, t thick across) swept along a path."""
        e = cq.Edge.makeSpline([V(*p) for p in points])
        pl = cq.Plane(origin=e.startPoint(), xDir=V(1, 0, 0), normal=e.tangentAt(0))
        prof = cq.Wire.makePolygon([pl.toWorldCoords((u, v)) for u, v in ((-t / 2, -w / 2), (t / 2, -w / 2), (t / 2, w / 2), (-t / 2, w / 2))], close=True)
        return cq.Solid.sweep(prof, [], cq.Wire.assembleEdges([e]), True)
    V = cq.Vector
    for sx in (-1, 1):
        x = sx * 101.5
        parts.append(strip([(x, -52, 80), (x, -84, 58), (x, -112, 30), (x, -130, 8)], 26, 7))
        parts.append(cq.Solid.makeCylinder(11, 6, V(x + sx * 3, -60, 78), V(sx, 0, 0)))   # pivot
    # broad chin bar joining the side strips
    chin = cq.Edge.makeSpline([V(*p) for p in [(-101, -130, 9), (-64, -160, 9), (0, -172, 9), (64, -160, 9), (101, -130, 9)]])
    pl = cq.Plane(origin=chin.startPoint(), xDir=V(0, 0, 1), normal=chin.tangentAt(0))
    prof = cq.Wire.makePolygon([pl.toWorldCoords((u, v)) for u, v in ((-9, -6), (9, -6), (9, 6), (-9, 6))], close=True)
    parts.append(cq.Solid.sweep(prof, [], cq.Wire.assembleEdges([chin]), True))
    # clear shield from under the brow to the chin bar
    top = cq.Edge.makeSpline([V(*p) for p in [(-98, -58, 90), (-70, -100, 90), (0, -121, 90), (70, -100, 90), (98, -58, 90)]])
    bot = cq.Edge.makeSpline([V(*p) for p in [(-98, -126, 17), (-62, -155, 17), (0, -166, 17), (62, -155, 17), (98, -126, 17)]])
    glass = [cq.Solid.makeLoft([cq.Wire.assembleEdges([top]), cq.Wire.assembleEdges([bot])], True)]
    # fabric face seal under the dome
    seal = cq.Workplane().ellipse(93, 118).workplane(offset=-50).center(0, -34).ellipse(72, 82).loft().translate((0, 0, 92))
    parts += seal.solids().vals()
    # rear harness ring and knob
    harness = ell(86, 104, 34, 46, 18).cut(ell(81, 99, 33, 47, 18)).intersect(box(-300, 300, 10, 300, 0, 400))
    parts += harness.solids().vals()
    parts.append(cq.Solid.makeCylinder(15, 16, V(0, 120, 40), V(0, 1, 0)))
    d = V(0, 0.85, 0.5).normalized()
    base = V(0, 124, 80)
    parts += [cq.Solid.makeCylinder(21, 10, base, d), cq.Solid.makeCylinder(16, 30, base, d)]
    return parts, glass, base + d * 30, d


MASK_STEP = HERE + "/step/mask.step"
MASK_AT = cq.Vector(-385, 235, 0)          # behind and left of the unit
MASK_FACE = cq.Vector(0.25, -0.97, 0)      # where the mask looks: at the camera, turned a little
PORT = cq.Vector(0, 38, -84)               # front cover centre, mask coordinates
PORT_DIR = cq.Vector(0, -0.32, -0.95)      # out of the front cover


def _mask_basis():
    f = MASK_FACE.normalized(); up = cq.Vector(0, 0, 1)
    r = up.cross(-f).normalized()          # mask +X
    return r, up, -f                       # images of mask +X, +Y (up), +Z (back)


def mask_point(v, point=True):
    r, u, b = _mask_basis()
    w = r * v.x + u * v.y + b * v.z
    return w + MASK_LIFT if point else w


def mask_and_hose():
    """Full-face mask from its STEP (cartridges and maker's logo left out), standing on
    the ground; the hose runs from the unit's bayonet socket into the front cover."""
    from OCP.gp import gp_Trsf
    from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform
    from OCP.BRep import BRep_Builder
    from OCP.TopoDS import TopoDS_Compound
    global MASK_LIFT
    src = [s for n, s in steploader.load(MASK_STEP) if n == "Mask2"][0]
    bld = BRep_Builder(); comp = TopoDS_Compound(); bld.MakeCompound(comp)
    for f in src.Faces():
        bb = f.BoundingBox()                # embossed logo on the front cover
        if -23 < bb.xmin and bb.xmax < 19 and 26 < bb.ymin and bb.ymax < 50 and bb.zmax < -68:
            continue
        bld.Add(comp, f.wrapped)
    r, u, b = _mask_basis()
    T = gp_Trsf(); T.SetValues(r.x, u.x, b.x, 0, r.y, u.y, b.y, 0, r.z, u.z, b.z, 0)
    mask = cq.Shape.cast(BRepBuilderAPI_Transform(comp, T, True).Shape())
    MASK_LIFT = cq.Vector(MASK_AT.x, MASK_AT.y, GROUND - mask.BoundingBox().zmin)
    mask = mask.translate(MASK_LIFT)
    end = mask_point(PORT); edir = mask_point(PORT_DIR, False).normalized()
    ring = [cq.Solid.makeCylinder(24, 7, end - edir * 3, edir)]   # adapter ring on the cover
    end = end + edir * 4
    m = [mask] + ring
    p0 = SOCKET + SOCKET_DIR * 4
    r = 16.0
    peak = cq.Vector((end.x + p0.x) / 2 + 10, (end.y + p0.y) / 2 + 30, end.z + 120)
    pts = [p0, p0 + SOCKET_DIR * 55 + cq.Vector(0, 0, -14), cq.Vector(-250, 150, GROUND + r + 2),
           end + edir * 70 + cq.Vector(0, 0, -end.z + GROUND + r + 2), end + edir * 25, end]
    path = cq.Workplane().spline([p.toTuple() for p in pts], tangents=[SOCKET_DIR.toTuple(), (-edir).toTuple()], includeCurrent=False)
    e = path.val()
    global HOSE_EDGE, HEAD_POINT
    HOSE_EDGE = e

    HEAD_POINT = lambda v: mask_point(cq.Vector(*v))   # mask-local point -> world (airflow overlay)
    L = e.Length()
    tube = cq.Solid.sweep(cq.Wire.makeCircle(14.5, e.startPoint(), e.tangentAt(0)), [], cq.Wire.assembleEdges([e]), True)
    h = [tube]
    pitch, cuff = 8.0, 16.0
    n = int((L - 2 * cuff) / pitch)
    for i in range(n + 1):                       # corrugation ribs
        u = (cuff + i * (L - 2 * cuff) / n) / L
        h.append(cq.Solid.makeTorus(15.2, 2.9, e.positionAt(u), e.tangentAt(u)))
    h.append(cq.Solid.makeCylinder(18.5, cuff, e.positionAt(0), e.tangentAt(0)))          # cuffs
    h.append(cq.Solid.makeCylinder(18.5, cuff, e.positionAt(1) - e.tangentAt(1) * cuff, e.tangentAt(1)))
    return m, [], h


# ---------------------------------------------------------------- scene + explode
GROUPS = {   # group: (start, direction mm, twist deg)
    "hose": (0.00, (-90, 70, 0), 0), "mask": (0.00, (-90, 70, 0), 0), "glass": (0.00, (-90, 70, 0), 0),
    "battery": (0.12, (-85, 0, 0), 0),
    "filter0": (0.22, (0, 0, 125), 160), "filter1": (0.27, (0, 0, 125), 160),
    "plenum": (0.36, (0, 0, 80), 0),
    "shell": (0.48, (0, 0, 42), 0),
    "adapter": (0.55, (-30 * 0.9, 30 * 0.43, 0), 0),
    "fixed": (2.0, (0, 0, 0), 0),
}
DUR = 0.42
ease = lambda x: 0 if x <= 0 else 1 if x >= 1 else x * x * (3 - 2 * x)

STEP_GROUP = {
    "top shell": "shell", "OLED sensor plate": "shell", "Front panel (placeholder)": "shell",
    "22 mm 16A button (placeholder)": "shell",
    "PAPR plenum (PETG)": "plenum", "PAPR seal tube (TPU)": "plenum",
    "Bayonet adapter (PETG)": "adapter", "Adapter fan gasket (TPU)": "adapter",
}


def build():
    G = {}
    for name, shape in steploader.load(STEP):
        G.setdefault(STEP_GROUP.get(name, "fixed"), []).append((shape, None))
    f = filter_cartridge()
    for i, (x, y) in enumerate(BOSSES):
        G[f"filter{i}"] = [(f.val(), (x, y, BOSS_TOP))]
    G["battery"] = [(m12_from_step(), None)]
    m, gl, h = mask_and_hose()
    G["mask"] = [(s, None) for s in m]
    G["glass"] = [(s, None) for s in gl]
    G["hose"] = [(s, None) for s in h]
    return G


def scene(G, t):
    out = []
    for g, items in G.items():
        s0, d, tw = GROUPS[g]
        p = ease((t - s0) / DUR) if s0 <= 1 else 0
        for shape, origin in items:
            s = shape
            if tw and p:
                s = s.rotate(cq.Vector(0, 0, 0), cq.Vector(0, 0, 1), tw * p)
            o = origin or (0, 0, 0)
            out.append((s.translate(cq.Vector(o[0] + d[0] * p, o[1] + d[1] * p, o[2] + d[2] * p)), g == "glass"))
    return out


# ---------------------------------------------------------------- render data
def hlr_lines(shapes):
    """Polygonal hidden-line removal (fast enough for the scanned-detail mask)."""
    from OCP.HLRBRep import HLRBRep_PolyAlgo, HLRBRep_PolyHLRToShape
    algo = HLRBRep_PolyAlgo()
    for s in shapes:
        BRepMesh_IncrementalMesh(s.wrapped, 0.25, False, 0.2, True)
        algo.Load(s.wrapped)
    algo.Projector(HLRAlgo_Projector(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(*V), gp_Dir(*X))))
    algo.Update()
    h = HLRBRep_PolyHLRToShape(); h.Update(algo)
    return _collect(h)


def hlr_lines_exact(shapes):
    algo = HLRBRep_Algo()
    for s in shapes:
        algo.Add(s.wrapped)
    algo.Projector(HLRAlgo_Projector(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(*V), gp_Dir(*X))))
    algo.Update(); algo.Hide()
    return _collect(HLRBRep_HLRToShape(algo))


def _collect(h):
    res = {}
    for key, comp in (("sharp", h.VCompound()), ("outline", h.OutLineVCompound()), ("smooth", h.Rg1LineVCompound())):
        lines = []
        if comp is not None and not comp.IsNull():
            ex = TopExp_Explorer(comp, TopAbs_EDGE)
            while ex.More():
                c = BRepAdaptor_Curve(TopoDS.Edge_s(ex.Current()))
                d = GCPnts_QuasiUniformDeflection(c, 0.15)
                if d.IsDone() and d.NbPoints() > 1:
                    lines.append([(d.Value(i).X(), d.Value(i).Y()) for i in range(1, d.NbPoints() + 1)])
                ex.Next()
        res[key] = lines
    return res


def mesh_tris(shapes):
    tris = []
    for s in shapes:
        BRepMesh_IncrementalMesh(s.wrapped, 0.8, False, 0.4, True)
        ex = TopExp_Explorer(s.wrapped, TopAbs_FACE)
        while ex.More():
            f = TopoDS.Face_s(ex.Current()); loc = TopLoc_Location()
            tr = BRep_Tool.Triangulation_s(f, loc)
            if tr is not None:
                T = loc.Transformation()
                pts = []
                for i in range(1, tr.NbNodes() + 1):
                    q = tr.Node(i).Transformed(T); pts.append(proj((q.X(), q.Y(), q.Z())))
                for i in range(1, tr.NbTriangles() + 1):
                    a, b, c = tr.Triangle(i).Get()
                    tris.append((pts[a - 1], pts[b - 1], pts[c - 1]))
            ex.Next()
    return tris


if __name__ == "__main__":
    N = int(sys.argv[1]); ks = [int(a) for a in sys.argv[2:]]
    G = build()
    for k in ks:
        t = k / (N - 1)
        sc = scene(G, t)
        solid = [s for s, g in sc if not g]; glass = [s for s, g in sc if g]
        lines = hlr_lines(solid)
        gl = hlr_lines(glass)                    # clear shield: its edges, hiding nothing
        for key in lines:
            lines[key] += gl[key]
        pickle.dump({"t": t, "lines": lines, "tris": mesh_tris(solid), "glass_tris": mesh_tris(glass)},
                    open(HERE + f"/frames/f{k:02d}.pkl", "wb"))
        print("frame", k, {kk: len(v) for kk, v in lines.items()}, flush=True)
