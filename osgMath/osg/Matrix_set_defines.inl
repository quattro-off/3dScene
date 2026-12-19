#define INNER_PRODUCT(a,b,r,c) \
     ((a)._mat[r][0] * (b)._mat[0][c]) \
    +((a)._mat[r][1] * (b)._mat[1][c]) \
    +((a)._mat[r][2] * (b)._mat[2][c]) \
    +((a)._mat[r][3] * (b)._mat[3][c])

#define INNER_PRODUCT3(a,b,r,c) \
     ((a)._mat[r][0] * (b)._mat[0][c]) \
    +((a)._mat[r][1] * (b)._mat[1][c]) \
    +((a)._mat[r][2] * (b)._mat[2][c])

#define SET_ROW(row, v1, v2, v3, v4 )    \
    _mat[(row)][0] = (v1); \
    _mat[(row)][1] = (v2); \
    _mat[(row)][2] = (v3); \
    _mat[(row)][3] = (v4);

#define SET_ROW3(row, v1, v2, v3)    \
    _mat[(row)][0] = (v1); \
    _mat[(row)][1] = (v2); \
    _mat[(row)][2] = (v3); \

#define SET_COL(col, v1, v2, v3, v4 )    \
    _mat[0][(col)] = (v1); \
    _mat[1][(col)] = (v2); \
    _mat[2][(col)] = (v3); \
    _mat[3][(col)] = (v4);

#define SET_COL3(col, v1, v2, v3)    \
    _mat[0][(col)] = (v1); \
    _mat[1][(col)] = (v2); \
    _mat[2][(col)] = (v3); \

#define QX  q._v[0]
#define QY  q._v[1]
#define QZ  q._v[2]
#define QW  q._v[3]