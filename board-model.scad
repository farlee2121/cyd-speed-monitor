mm = 1.0; // millimeter, 
$fs = 0.5; // decrease the line segment size so my screw holes actually look circle-ish

// TODO: I should get a caliper and confirm the measurements
//      I should also check my dimensions against measurements of another case model
radar_height = 70;
radar_width = 35;
radar_depth = 1;
radar_screw_inset = 1.6;
radar_screw_hole_diameter = 2;
// the longest screw I have 7mm, but if I make more than a prototype I'd probably get a shorter screw
radar_screw_depth = 7;
// radar_inset_from_case = 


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

module cyd_model(){
    cyd_depth = 1.6;
    module board(){
        linear_extrude(cyd_depth)
        square([cyd_width, cyd_height], true);
    }
    module screw_holes(){
        epsilon = 0.2;
        for(x= [1,-1], y = [1,-1])
            translate([x * (cyd_width / 2 - cyd_screw_inset), y * (cyd_height / 2 - cyd_screw_inset), -epsilon])
            cylinder(h = cyd_depth + 2*epsilon, d = cyd_screw_hole_diameter);
    }

    module usb_c(){
    }
    module display(){
        linear_extrude(cyd_screw_depth)
        square([cyd_width, cyd_screen_height], true);
    }

    difference(){
        board();
        screw_holes();
    }
    translate([0,0, cyd_depth]) display();
    
}



//translate([cyd_width,0,0]) 
cyd_model();