local blend_space = 
{
    name = 'bs_move_simple',
    type = '2D',
    loop = true,
    x_axis = {name = 'direction', default_value = 0},
    y_axis = {name = 'speed', default_value = 0},

	{x = 0,     y = 0, animation = 'Stand_Idle_Short'},
    {x = 45,    y = 0, animation = 'Stand_Idle_Short'},
    {x = 90,    y = 0, animation = 'Stand_Idle_Short'},
    {x = -45,   y = 0, animation = 'Stand_Idle_Short'},
    {x = -90,   y = 0, animation = 'Stand_Idle_Short'},
	{x = 135,   y = 0, animation = 'Stand_Idle_Short'},
    {x = -135,  y = 0, animation = 'Stand_Idle_Short'},
    {x = 180,   y = 0, animation = 'Stand_Idle_Short'},
	{x = -180,  y = 0, animation = 'Stand_Idle_Short'},
	
	{x = 0,     y = 50, animation = 'Walk_F_Loop'},
    {x = 45,    y = 50, animation = 'Walk_FL_Loop'},
    {x = 90,    y = 50, animation = 'Walk_L_Loop'},
    {x = -45,   y = 50, animation = 'Walk_FR_Loop'},
    {x = -90,   y = 50, animation = 'Walk_R_Loop'},
	{x = 135,   y = 50, animation = 'Walk_BL_BkPd_Loop'},
    {x = -135,  y = 50, animation = 'Walk_BR_BkPd_Loop'},
    {x = 180,   y = 50, animation = 'Walk_B_Loop'},
	{x = -180,  y = 50, animation = 'Walk_B_Loop'},
	

	
    principal_motion = 
    {
        params = {'root_distance'},
        fun = function (param)
            return TranslationMatrix(param, 0, 0);
        end,
    },
};
global_blend_space = blend_space;
return blend_space;		