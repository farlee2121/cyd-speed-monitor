include <lib/BOSL2/std.scad>
mm = 1.0; // millimeter, 
$fs = 0.5; // decrease the line segment size so my screw holes actually look circle-ish
$vpd = 192;

cyd_height = 86;
cyd_width = 50;
cyd_board_depth = 1.6;
cyd_screen_depth = 4;
cyd_screen_height = 69.5;
cyd_screw_hole_diameter = 3;
cyd_inset_to_edge_of_screw_hole = 2.75;
cyd_screw_inset = cyd_inset_to_edge_of_screw_hole + (cyd_screw_hole_diameter/2); //3.5;

sd_card_width = 11; // probably want to give it a bit of margin
sd_card_height = 1;
sd_card_protrusion = 2.5;
sd_module_width = 15; 
sd_module_depth = 14.5; 
sd_module_height = 2; 
sd_inset_from_usb_side = 31.5;

cn1_inset_from_usb_side = 52;
cn1_width = 7;
cn1_depth = 5.5; // depth assumes a pico blade is plugged into the port
cn1_height = 3.3;
cn1_protrusion = 0.5;

module cyd_model(){
    cyd_inset_to_edge_of_screw_hole = 2.75;

    module board(){
        epsilon = 0.2;
        // since I'm using BOSL2 I don't need the 2D offset to create rounded corners
        attachable(size = [cyd_width, cyd_height, cyd_board_depth]){
            diff(){
                cuboid([cyd_width, cyd_height, cyd_board_depth])
                attach(BOT, BOT, 
                    align = [FRONT+RIGHT, FRONT+LEFT, BACK+RIGHT, BACK+LEFT], 
                    inside = true, 
                    inset = cyd_inset_to_edge_of_screw_hole, 
                    shiftout = epsilon) 
                cylinder(h = cyd_board_depth + 2*epsilon, d = cyd_screw_hole_diameter, center = true);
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
        // https://en.wikipedia.org/wiki/USB_hardware#micro_connectors
        // https://en.wikipedia.org/wiki/USB_hardware#micro_connectors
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
            children();
        }
    }

    module sd_module(){
        dim = [sd_module_depth, sd_module_width, sd_module_height];
        attachable(dim){
            color_this("silver") cuboid(dim, anchor = BOT+FRONT)
                attach(FRONT, BACK, align=TOP+LEFT, inset = 0.2)
                color("black")cuboid([sd_card_width, sd_card_protrusion, sd_card_height]);
            children();
        }
    }

    module cn1(){
        dim = [cn1_width, cn1_depth, cn1_height];
        attachable(dim){
            color("white")
            cuboid(dim, anchor = BOT+FRONT);
            children();
        }
    }


    board(){
        attach(BOT, TOP) screen();
        attach(TOP, BOT, align = FRONT) usb_c();
        attach(TOP, BOT, align = FRONT+RIGHT) left(9.5) micro_usb();
        attach(TOP, BOT, align = RIGHT+FRONT) 
            rot(90)
            right(sd_inset_from_usb_side + sd_module_width/2)
            back(0.2)
            sd_module();

        attach(TOP, BOT, align = RIGHT+FRONT) 
            rot(90)
            right(cn1_inset_from_usb_side + cn1_width/2)
            fwd(cn1_protrusion)
            cn1();
    }
    
}


cyd_model();