/* [View] */
part = "assembly"; // [assembly, base, lid]
lid_lift = 0; // [0:1:60]

/* [Hidden] */
$fn = 32;

board_pts = [
    [0, 0],
    [80.025, 0],
    [73.650, 51],
    [6.375, 51]
];

holes = [
    [8.812, 48.000],
    [76.712, 3.200],
    [3.312, 3.000]
];

gap = 0.8;
wall = 3.0;
ledge = 1.6;
lip = wall - ledge;
lid_t = 2.0;
lid_play = 0.35;
floor_t = 2.0;
standoff_h = 4.0;
standoff_od = 5.6;
pilot_d = 1.6;
pilot_depth = 3.2;
pcb_t = 1.6;
above = 32.0;
hex_af = 4.8;
hex_web = 1.2;
wall_hex_web = 2.0;
end_margin = 5.5;

inner_h = standoff_h + pcb_t + above;
ledge_z = floor_t + inner_h;
pcb_z = floor_t + standoff_h;
hex_dx = hex_af + hex_web;
hex_dy = hex_dx * sqrt(3) / 2;
hex_r = hex_af / sqrt(3);
wall_hex_dx = hex_af + wall_hex_web;
wall_hex_dy = wall_hex_dx * sqrt(3) / 2;

function vnorm(v) = v / norm(v);

function line_hit(p, d, q, e) =
    let (
        c = d[0] * e[1] - d[1] * e[0],
        w = q - p,
        t = (w[0] * e[1] - w[1] * e[0]) / c
    )
    p + d * t;

function offset_poly(pts, d) = [
    for (i = [0:len(pts) - 1])
        let (
            n = len(pts),
            prev = pts[(i + n - 1) % n],
            cur = pts[i],
            next = pts[(i + 1) % n],
            d0 = vnorm(cur - prev),
            d1 = vnorm(next - cur),
            n0 = vnorm([d0[1], -d0[0]]),
            n1 = vnorm([d1[1], -d1[0]])
        )
        line_hit(prev + n0 * d, d0, cur + n1 * d, d1)
];

function crosses(p, a, b) =
    (a[1] > p[1]) != (b[1] > p[1])
        ? p[0] < (b[0] - a[0]) * (p[1] - a[1]) / (b[1] - a[1]) + a[0]
        : false;

function pip(p, pts) =
    len([
        for (i = [0:len(pts) - 1])
            if (crosses(p, pts[i], pts[(i + 1) % len(pts)]))
                1
    ]) % 2 == 1;

function clear_of_posts(p) =
    min([for (h = holes) norm([p[0] - h[0], p[1] - h[1]])])
        > standoff_od / 2 + hex_af / 2 + 1.4;

module poly2d(pts) {
    polygon(pts);
}

module hex2d() {
    rotate(30)
        circle(r = hex_af / sqrt(3), $fn = 6);
}

module wall_hex() {
    rotate([90, 0, 0])
        linear_extrude(wall + 0.8, center = true)
            hex2d();
}

module pilot() {
    translate([0, 0, -0.05])
        cylinder(h = pilot_depth - 0.35, d = pilot_d);
    translate([0, 0, pilot_depth - 0.5])
        cylinder(h = 0.7, d1 = pilot_d, d2 = pilot_d + 0.8);
}

module posts() {
    for (h = holes)
        translate([h[0], h[1], floor_t - 0.02])
            cylinder(h = standoff_h + 0.02, d = standoff_od);
}

module pilots() {
    for (h = holes)
        translate([h[0], h[1], floor_t + standoff_h - pilot_depth])
            pilot();
}

port_clear = 8;

function in_box(p, o, s) =
    p[0] >= o[0] && p[0] <= o[0] + s[0]
    && p[1] >= o[1] && p[1] <= o[1] + s[1]
    && p[2] >= o[2] && p[2] <= o[2] + s[2];

function near_power(p) =
    in_box(p, [13 - port_clear, 49 - port_clear, 4 - port_clear],
        [19 + 2 * port_clear, 10 + 2 * port_clear, 18 + 2 * port_clear])
    || in_box(p, [72 - port_clear, 13 - port_clear, pcb_z - port_clear],
        [16 + 2 * port_clear, 12 + 2 * port_clear, 18 + 2 * port_clear]);

module wall_vents() {
    mid = offset_poly(board_pts, gap + wall / 2);
    z0 = floor_t + 1.0 + hex_r;
    z1 = ledge_z - 2.6 - 1.4 - hex_r;
    rows = max(1, floor((z1 - z0) / wall_hex_dy + 1.01));
    z_start = z0;
    for (i = [0:len(mid) - 1]) {
        a = mid[i];
        b = mid[(i + 1) % len(mid)];
        u = b - a;
        L = norm(u);
        ang = atan2(u[1], u[0]);
        cols = floor((L - 2 * end_margin) / wall_hex_dx);
        if (cols >= 1) {
            x_start = -(cols - 1) * wall_hex_dx / 2;
            for (col = [0:cols - 1], row = [0:rows - 1]) {
                x = x_start + col * wall_hex_dx + (row % 2) * wall_hex_dx / 2;
                z = z_start + row * wall_hex_dy;
                p = (a + b) / 2 + [cos(ang) * x, sin(ang) * x];
                if (abs(x) < L / 2 - end_margin
                    && i != 3
                    && (i != 0 || z - hex_r >= 18)
                    && !near_power([p[0], p[1], z])
                    && !(i == 2 && row == rows - 1
                        && x > L / 2 - end_margin - wall_hex_dx))
                    translate((a + b) / 2)
                        rotate([0, 0, ang])
                            translate([x, 0, z])
                                wall_hex();
            }
        }
    }
}

module area_vents(region, avoid_posts = false) {
    span = 110;
    cols = floor(span / hex_dx);
    rows = floor(span / hex_dy);
    for (col = [0:cols], row = [0:rows]) {
        p = [
            col * hex_dx + (row % 2) * hex_dx / 2 - 10,
            row * hex_dy - 10
        ];
        if (pip(p, region) && (!avoid_posts || clear_of_posts(p)))
            translate([p[0], p[1]])
                hex2d();
    }
}

module floor_vents() {
    translate([0, 0, -0.2])
        linear_extrude(floor_t + 0.4)
            area_vents(offset_poly(board_pts, -2.2), true);
}

module finger_scoops() {
    outer = offset_poly(board_pts, gap + wall);
    for (i = [0, 2]) {
        a = outer[i];
        b = outer[(i + 1) % len(outer)];
        u = vnorm(b - a);
        n = [u[1], -u[0]];
        ang = atan2(u[1], u[0]);
        translate((a + b) / 2 - n * wall / 2)
            rotate([0, 0, ang])
                translate([0, 0, ledge_z - 2.6])
                    linear_extrude(lid_t + 3.4)
                        hull() {
                            translate([-7, 0])
                                circle(d = wall + 1.6);
                            translate([7, 0])
                                circle(d = wall + 1.6);
                        }
    }
}

module lip_solid() {
    mouth = offset_poly(board_pts, gap + ledge + 0.45);
    seat = offset_poly(board_pts, gap + ledge);
    difference() {
        linear_extrude(lid_t + 0.02)
            poly2d(offset_poly(board_pts, gap + wall));
        hull() {
            translate([0, 0, -0.05])
                linear_extrude(0.1)
                    poly2d(seat);
            translate([0, 0, lid_t - 0.05])
                linear_extrude(0.1)
                    poly2d(mouth);
        }
    }
}

module power_ports() {
    translate([13, 49, 4])
        cube([19, 10, 18]);
    translate([72, 13, pcb_z])
        cube([16, 12, 18]);
}

module base() {
    difference() {
        union() {
            linear_extrude(ledge_z)
                poly2d(offset_poly(board_pts, gap + wall));
            translate([0, 0, ledge_z - 0.02])
                lip_solid();
        }
        translate([0, 0, floor_t - 0.02])
            linear_extrude(inner_h + 0.04)
                poly2d(offset_poly(board_pts, gap));
        floor_vents();
        wall_vents();
        finger_scoops();
        power_ports();
    }
    difference() {
        posts();
        pilots();
    }
}

module lid() {
    outline = offset_poly(board_pts, gap + ledge - lid_play);
    vents = offset_poly(board_pts, gap + ledge - lid_play - hex_r - 2.4);
    difference() {
        linear_extrude(lid_t)
            poly2d(outline);
        translate([0, 0, -0.2])
            linear_extrude(lid_t + 0.4)
                area_vents(vents);
    }
}

module board_model() {
    translate([0, 0, floor_t + standoff_h])
        color([0.13, 0.42, 0.24, 0.9])
            linear_extrude(pcb_t)
                difference() {
                    poly2d(board_pts);
                    for (h = holes)
                        translate(h)
                            circle(d = 2.2, $fn = 20);
                }
    for (h = holes)
        translate([h[0], h[1], floor_t + standoff_h + pcb_t])
            color([0.78, 0.80, 0.82])
                cylinder(h = 1.6, d = 3.8, $fn = 20);
}

case_orange = [0.95, 0.40, 0.13];

module controller_case() {
    color(case_orange)
        base();
    translate([0, 0, ledge_z + lid_lift])
        color(case_orange)
            lid();
    board_model();
}

function controller_lid_z() = ledge_z;

function controller_outer() = offset_poly(board_pts, gap + wall);

function controller_span() =
    let (
        o = offset_poly(board_pts, gap + wall),
        xs = [for (p = o) p[0]],
        ys = [for (p = o) p[1]]
    )
    [min(xs), max(xs), min(ys), max(ys)];

if (part == "base")
    base();
else if (part == "lid")
    lid();
else
    controller_case();
