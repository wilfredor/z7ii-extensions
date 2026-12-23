/* Profiles are selected using the grayscale mean before input compensation. */
enum { PORTRAIT_DIM_MEAN=42 };
static const int coarse_dim_head[3]={0,64,-112};
static const int fine_dim_head[2]={-168,-160};
struct portrait_dim_profile {
    unsigned cutoff,target,cap;
    int coarse[3],fine[2],coarse_box[4],fine_box[4],margin,coarse_agree;
};
static const struct portrait_dim_profile portrait_dim_profiles[]={
    {18,96,1280,{0,64,-112},{-168,-160},{0,0,0,0},{0,0,0,0},192,-32},
    {29,96,1280,{0,64,-112},{-168,-160},{0,0,0,0},{0,0,0,0},192,0},
};
#ifndef Z72_SUBJECT_AF_SLAVE
static unsigned portrait_profile(unsigned mean)
{
    if (!mean || mean>PORTRAIT_DIM_MEAN) return 0;
    for (unsigned i=0;i<sizeof(portrait_dim_profiles)/sizeof(portrait_dim_profiles[0]);++i)
        if (mean<=portrait_dim_profiles[i].cutoff) return 2+i;
    return 1;
}
#endif
