include <lib/BOSL2/std.scad>
mm = 1.0; // millimeter, 
$fs = 0.5; // decrease the line segment size so my screw holes actually look circle-ish
$vpd = 192;

cyd_height = 86;
cyd_width = 50;
cyd_screw_inset = 3.5;
cyd_screen_depth = 4;
cyd_screen_height = 69.5;
cyd_screw_depth = 8;
cyd_screw_hole_diameter = 3;

usb_width = 20; // just going to leave both ports open. 18mm width for both. probably want a bit more margin
usb_height = 5; // I think usb-c is 4mm, but give it a bit of clearance
usb_inset_right = 9;
usb_inset_top = 6.5;

sd_width = 11; // probably want to give it a bit of margin
sd_height = 1;
sd_inset_from_usb_side = 32;


// Hmm this is the space I need to accomodate the pin connection, but I also need to account for the thickness of the case
case_depth = 35;
case_thickness = 4;
case_corner_radius = 2; //TODO
// case_inner_margin



module cyd_model(){
    cyd_depth = 1.6;
    cyd_inset_to_edge_of_screw_hole = 2.75;

    module board(){
        epsilon = 0.2;
        // since I'm using BOSL2 I don't need the 2D offset to create rounded corners.
        // instead it's better to use cube so I have attach points for align and attach
        attachable(size = [cyd_width, cyd_height, cyd_depth]){
            diff(){
                cuboid([cyd_width, cyd_height, cyd_depth])
                attach(BOT, BOT, 
                    align = [FRONT+RIGHT, FRONT+LEFT, BACK+RIGHT, BACK+LEFT], 
                    inside = true, 
                    inset = cyd_inset_to_edge_of_screw_hole, 
                    shiftout = epsilon) 
                cylinder(h = cyd_depth + 2*epsilon, d = cyd_screw_hole_diameter, center = true);
            }
            children();
        }
    }
    module screw_holes(){
        epsilon = 0.2;
        for(x= [1,-1], y = [1,-1])
            translate([x * (cyd_width / 2 - cyd_screw_inset), y * (cyd_height / 2 - cyd_screw_inset), 0])
            cylinder(h = cyd_depth + 2*epsilon, d = cyd_screw_hole_diameter, center = true);
    }

    module usb_c(){
        // https://en.wikipedia.org/wiki/USB-C
        // https://github.com/MacroMan/openscad-models/blob/main/modules/usb-c-plug.scad
        dimensions = [8.34, 6.2, 2.56];
        attachable(size = dimensions){
            recolor("silver") 
            cuboid(dimensions, rounding=1.185, edges=[TOP+LEFT, TOP+RIGHT, BOTTOM+LEFT, BOTTOM+RIGHT]);
            children();
        }
    }
    
    module micro_usb(){
        // https://en.wikipedia.org/wiki/USB-C
        // https://github.com/MacroMan/openscad-models/blob/main/modules/usb-c-plug.scad
        dimensions = [6.9, 5, 1.85];
        attachable(size = dimensions){
            recolor("silver") 
            cuboid(dimensions, chamfer=1.185, edges=[BOTTOM+LEFT, BOTTOM+RIGHT]);
            children();
        }
    }
    
    module screen(){
        attachable(size = [cyd_width, cyd_screen_height, cyd_screen_depth]){
            cuboid([cyd_width, cyd_screen_height, cyd_screen_depth]);
            // linear_extrude(cyd_screen_depth)
            //     square([cyd_width, cyd_screen_height], true);
            children();
        }
    }


    board(){
        attach(BOT, TOP) screen();
        attach(TOP, BOT, align = FRONT) usb_c();
        attach(TOP, BOT, align = FRONT+LEFT) right(9.5) micro_usb();
    }
    
}


cyd_model();