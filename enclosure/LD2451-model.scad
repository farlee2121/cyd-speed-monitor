mm = 1.0; // millimeter, 
$fs = 0.5; // decrease the line segment size so my screw holes actually look circle-ish

radar_height = 70;
radar_width = 35;
radar_depth = 1;
radar_screw_inset = 1.6;
radar_screw_hole_diameter = 2;
// the longest screw I have 7mm, but if I make more than a prototype I'd probably get a shorter screw
radar_screw_depth = 7;
// radar_inset_from_case = 
module radar_model (){
    module board(){
        linear_extrude(radar_depth) 
            square([radar_width, radar_height], center = true);
    }
    module screw_holes() {
        epsilon = 0.2;
        for(x= [1,-1], y = [1,-1])
            translate([x * (radar_width / 2 - radar_screw_inset), y * (radar_height / 2 - radar_screw_inset), -epsilon])
            cylinder(h = radar_depth + 2*epsilon, d = radar_screw_hole_diameter);
    }
    difference(){
        board();
        screw_holes();        
    }
}

radar_model();