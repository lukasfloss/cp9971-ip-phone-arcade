#include "arcade.h"

// Original 94 x 37 artwork. The upper left sits under the game number.
static const unsigned char foundry[][95]={
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~~======+++++++++++++++*++++++++++++++++++=========~~~~~~~~~~~~~~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~===+++++++++++++++++*****************+++++++======!====================",
    "~~~~~~~~~~~~~~~=======+!++++++++++++*********UUUUUUUUUUU***+++++++++++.==.==.===============!=",
    "=======================.+++++++************UUUUAAAAAoooUUU*****+++++++.+..++.++++===========.=",
    "==============+++++++.+.+++**********ooooooooooAAAAAAAoooooooo*****+++.-=.+*.*++!+++++++++.+.+",
    "*******************+*.*..*.****ooooooooooUUUAAAMMWWWMMAAAUUUo**********-.......*.*********.*..",
    "**++++++++++++++++***....*.oooooxxxxxxxxxxooAMWWWWWWWWWMAxxxxxxxxxoooo*~O~~~...*.*********....",
    "++++++++************+...=*.****ooooxxxxxxOOAMWWWWWWWWWWWMAOxxxxxx*oo***........*.*****~***....",
    "ooooooooooooooooooo*....=.***********xxoUOOOWWWWWWWWWWWWWMAOOOOOO*O=====         *****~o+.....",
    "oooooooooo********.*....=.****xxx*xxxxxxMMMMMMWWWWWWWWWWWWAOOOOOO**~OOOO~OO~     ooooo~o+.....",
    "******************      +++++oooo*ooOOUOOAMWWWWWWWWWWWWWWWMAAoooo**              ....~~.+~~~~.",
    "xxxxxxxxxxxxxxxxxx  O OO  xxxxx*x*xxxxxxAAMWWWWWWWWWWWWWWWMAxUU****              ....~~x+.....",
    "xxxxxxxxxxxxxxxx--           OO*O*OOOOOOOAWWWWWWWWWWWWWAAAAA*xx*****-*----------.*.Ox~~x+.x...",
    "------xxxxxOOO--O-.........*U*****UUU+OOOAWWWWWWWWWWWWWWWWWA*OO+****U*=~- . . ...*.xx~~x+.....",
    "--------------x--x      ~~~~ ***xx**O+UUUUUUUMMMWWMMWWMMMMWA*++++**.O*=~- i * .....~~~~~+.x...",
    "-----*-xxxxx*--*xU... ...~=*U****x**++UUUAMWWWWWWWWWWWWWWW***++++**.U*=~- i * .xx..~~~~~+.....",
    "-----*~~~----***.x..* i.*~=*A++*****++AoAAMWWWWWWWWWWMMMMW**x++++*-.U*=~- i * .....~~~~~+.....",
    "--+oo*~~~+++++++..... ...~=*+.+++***++UoUUAWWoWWWWWAAAAUUU***x+o+*O.x*=~- i * .*...*****+.....",
    "-----*~~~++++===..~.. i..~=*+.--+oo*++AoooAAAoAWMMMMMMWWoM+**x+++*=-+*=~- . . .....~~~~~+.....",
    ".---------x---x-..~.. ....=*+xx-++++++++oo+AMoooMMWWWWoWoA+**x+o++A-+*=~- ... ....~~~~x~~~....",
    "...............---~.. ........-o++A+++++oo+xxoooxxxxWWoMox+**x+++****.........................",
    "   ..-....---....---. ........*++++~+++++++xxoooxxxxooooox+++x++=..--OOO-O-.............-... .",
    "      ...  .........--..=..........~oooo+++oooooxxxxo+ooo+++x.....................-----...    ",
    "           ... .............O.++++.~~~OOOOOO+ooooooooOoooxxA=.+x+..........+++~~....**~~U~ ...",
    "   .......        ...~~~~~.........~====+++++A+oooooo+A++====...------~~~~~~~.....~~~~~~~...  ",
    "    ........        ......~~****-----==A==========++++=======.---~~~~--..........~~~~~~x~x~   ",
    "    .....x-U--            ......--xx-===========O*x*+==-=======------........                 ",
    "   ---   ---**---  ++oo+....~~~~.--====---o==Ax*===--------xx====----xxxx...           ....   ",
    "       ......    -*-    ++  ...~~~~=----==AA**++~~~~-----------===---++.   xx      xxxx   -   ",
    "        ~~Ux.. ......-**---     ====--====oOxxMMAMAOO++~~~~~~~---==-          -**---..........",
    "   ~~~~*****.    ..........     ..--====---====*==AAMMAxxO+++++----=-.      -- ..... .......  ",
    "----**      ....  ......  -x-       ..--==---~~~~+**xxxAMMAAO++oo+-....    ....    ~O*~... ~* ",
    "--      ........      ----         ....========OOAAOAMWMMxxO+++-===..                  ----Ux-",
    "..........    ~xx~     --      ....=====ooOOxxxMMMMAxx+~~++=====     ..         .~~           ",
    "                   ~x~       ...=====oOOOAMMMMAxxOO++~~~~==-xx.    ---**--  ~~O*              ",
    "                              ====OOOAAMWWAAxxoA+++-----=      ---*--   ...~~...........      ",
    "                        ~x~     ~OOAAOOAAMMMMOOOOo++xxx    --**---..................          ",
};

void skyline(int x,int y,unsigned timer) {
    static const int paint[]={
        [' ']=0x100f1a, ['.']=0x221628, ['-']=0x3b1a2c, ['~']=0x572032,
        ['=']=0x792032, ['+']=0x992533, ['*']=0xbb2f2c, ['o']=0xda4229,
        ['x']=0xee5826, ['O']=0xfe772b, ['U']=0xff9c33, ['A']=0xffc650,
        ['M']=0xffe277, ['W']=0xfff7bf, ['!']=0xff5050, ['i']=0x89ede7,
    };
    // Draw horizontal runs. The warning lights blink out of phase.
    for(int j=0;j<37;j++) {
        const unsigned char *row=foundry[j];
        for(int i=0;i<94;) {
            int start=i, ink=row[i++];
            while(i<94 && row[i]==ink) i++;
            int c=paint[ink];
            if(ink=='!' && ((timer+start*7u)&64u)) c=0xffbd66;
            rect(x+start,y+j,i-start,1,c);
        }
    }

    // Highlights follow the bends of the lava stream towards the viewer.
    static const uint8_t flow[][2]={
        {43,28},{44,29},{47,29},{50,30},{53,30},{55,31},{57,31},{56,32},
        {53,32},{50,33},{48,33},{45,34},{42,34},{41,35},{39,35},{37,36}
    };
    for(int i=0;i<16;i+=4) {
        const uint8_t *pt=flow[((timer>>2)+i)&15];
        rect(x+pt[0],y+pt[1],1+(pt[1]>=32),1,0xffed92);
    }

    // Embers rise, drift right and cool. No state shared with the games.
    static const uint8_t vents[][2]={
        {7,31},{21,34},{27,27},{34,33},{59,34},{69,27},{77,34},{86,28}
    };
    for(int i=0;i<8;i++) {
        int age=((timer>>2)+i*7)&15;
        if(age<12) pixel(x+vents[i][0]+age/3,y+vents[i][1]-age,
                         age<4?0xffdc70:age<8?0xff8034:0xd43e2d);
    }
}
