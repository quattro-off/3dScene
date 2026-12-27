namespace osg {

inline void Matrixf::operator += (const Matrixf& m)
{
    //auto* p1 = ptr();
    //const auto* p2 = m.ptr();
    for(int i = 0; i < 4; ++i){
        _mat[i][0] += m._mat[i][0];
        _mat[i][1] += m._mat[i][1];
        _mat[i][2] += m._mat[i][2];
        _mat[i][3] += m._mat[i][3];
    }
}

inline void Matrixf::mult4x3(const Matrixf &l, const Matrixf &r){
	if (&l==this)[[unlikely]]
    {
        postMult4x3(r);
        return;
    }
    if (&r==this)[[unlikely]]
    {
        preMult4x3(l);
        return;
    }

	_mat[0][0] = l._mat[0][0] * r._mat[0][0] + l._mat[0][1] * r._mat[1][0] + l._mat[0][2] * r._mat[2][0];
	_mat[0][1] = l._mat[0][0] * r._mat[0][1] + l._mat[0][1] * r._mat[1][1] + l._mat[0][2] * r._mat[2][1];
	_mat[0][2] = l._mat[0][0] * r._mat[0][2] + l._mat[0][1] * r._mat[1][2] + l._mat[0][2] * r._mat[2][2];
//	_mat[0][3] = 0;
	_mat[1][0] = l._mat[1][0] * r._mat[0][0] + l._mat[1][1] * r._mat[1][0] + l._mat[1][2] * r._mat[2][0];
	_mat[1][1] = l._mat[1][0] * r._mat[0][1] + l._mat[1][1] * r._mat[1][1] + l._mat[1][2] * r._mat[2][1];
	_mat[1][2] = l._mat[1][0] * r._mat[0][2] + l._mat[1][1] * r._mat[1][2] + l._mat[1][2] * r._mat[2][2];
//	_mat[1][3] = 0;
	_mat[2][0] = l._mat[2][0] * r._mat[0][0] + l._mat[2][1] * r._mat[1][0] + l._mat[2][2] * r._mat[2][0];
	_mat[2][1] = l._mat[2][0] * r._mat[0][1] + l._mat[2][1] * r._mat[1][1] + l._mat[2][2] * r._mat[2][1];
	_mat[2][2] = l._mat[2][0] * r._mat[0][2] + l._mat[2][1] * r._mat[1][2] + l._mat[2][2] * r._mat[2][2];
//	_mat[2][3] = 0;
	_mat[3][0] = l._mat[3][0] * r._mat[0][0] + l._mat[3][1] * r._mat[1][0] + l._mat[3][2] * r._mat[2][0] + l._mat[3][3] * r._mat[3][0];
	_mat[3][1] = l._mat[3][0] * r._mat[0][1] + l._mat[3][1] * r._mat[1][1] + l._mat[3][2] * r._mat[2][1] + l._mat[3][3] * r._mat[3][1];
	_mat[3][2] = l._mat[3][0] * r._mat[0][2] + l._mat[3][1] * r._mat[1][2] + l._mat[3][2] * r._mat[2][2] + l._mat[3][3] * r._mat[3][2];
	_mat[3][3] = l._mat[3][3] * r._mat[3][3];
}

inline void Matrixf::preMult4x3( const Matrixf& other )
{
#if 0
    // brute force method requiring a copy
    Matrixd tmp(other* *this);
    *this = tmp;
#else
    // more efficient method just use a value_type[4] for temporary storage.
    value_type t[4];
    for(int col=0; col<3; ++col) {
        t[0] = INNER_PRODUCT3( other, *this, 0, col );
        t[1] = INNER_PRODUCT3( other, *this, 1, col );
        t[2] = INNER_PRODUCT3( other, *this, 2, col );
        SET_COL3(col, t[0], t[1], t[2])
    }

    t[0] =  INNER_PRODUCT(other, *this, 3, 0); 
	t[1] =  INNER_PRODUCT(other, *this, 3, 1); 
	t[2] =  INNER_PRODUCT(other, *this, 3, 2);
	t[3] =  (this->_mat[3][3] * other._mat[3][3]);
    SET_COL(3, t[0], t[1], t[2], t[3])
#endif
}

inline void Matrixf::postMult4x3( const Matrixf& other )
{
    // brute force method requiring a copy
#if 0
    Matrixf tmp(*this * other);
     *this = tmp;
#else
    // more efficient method just use a value_type[4] for temporary storage.
    value_type t[4];
    for(int row=0; row<3; ++row)
    {
        t[0] = INNER_PRODUCT3( *this, other, row, 0 );
        t[1] = INNER_PRODUCT3( *this, other, row, 1 );
        t[2] = INNER_PRODUCT3( *this, other, row, 2 );
        SET_ROW3(row, t[0], t[1], t[2])
    }

    t[0] =  INNER_PRODUCT(*this, other, 3, 0); 
	t[1] =  INNER_PRODUCT(*this, other, 3, 1); 
	t[2] =  INNER_PRODUCT(*this, other, 3, 2); 
	t[3] =  (this->_mat[3][3] * other._mat[3][3]);
    SET_ROW(3, t[0], t[1], t[2], t[3])
#endif
}

#if 0

inline void Matrixf::mult(const Matrixf &l, const Matrixf &r)
{
	if(&l == this)[[unlikely]]
	{
		postMult(r);
		return;
	}
	if(&r == this)[[unlikely]]
	{
		preMult(l);
		return;
	}

	// PRECONDITION: We assume neither &lhs nor &rhs == this
	// if it did, use preMult or postMult instead
	_mat[0][0] = INNER_PRODUCT(l, r, 0, 0);
	_mat[0][1] = INNER_PRODUCT(l, r, 0, 1);
	_mat[0][2] = INNER_PRODUCT(l, r, 0, 2);
	_mat[0][3] = INNER_PRODUCT(l, r, 0, 3);

	_mat[1][0] = INNER_PRODUCT(l, r, 1, 0);
	_mat[1][1] = INNER_PRODUCT(l, r, 1, 1);
	_mat[1][2] = INNER_PRODUCT(l, r, 1, 2);
	_mat[1][3] = INNER_PRODUCT(l, r, 1, 3);

	_mat[2][0] = INNER_PRODUCT(l, r, 2, 0);
	_mat[2][1] = INNER_PRODUCT(l, r, 2, 1);
	_mat[2][2] = INNER_PRODUCT(l, r, 2, 2);
	_mat[2][3] = INNER_PRODUCT(l, r, 2, 3);

	_mat[3][0] = INNER_PRODUCT(l, r, 3, 0);
	_mat[3][1] = INNER_PRODUCT(l, r, 3, 1);
	_mat[3][2] = INNER_PRODUCT(l, r, 3, 2);
	_mat[3][3] = INNER_PRODUCT(l, r, 3, 3);
}

inline void Matrixf::preMult(const Matrixf& other)
{
	// brute force method requiring a copy
	//Matrix_implementation tmp(other* *this);
	// *this = tmp;

	// more efficient method just use a value_type[4] for temporary storage.
	value_type t[4];
	for(int col = 0; col<4; ++col) {
		t[0] = INNER_PRODUCT(other, *this, 0, col);
		t[1] = INNER_PRODUCT(other, *this, 1, col);
		t[2] = INNER_PRODUCT(other, *this, 2, col);
		t[3] = INNER_PRODUCT(other, *this, 3, col);
		_mat[0][col] = t[0];
		_mat[1][col] = t[1];
		_mat[2][col] = t[2];
		_mat[3][col] = t[3];
	}

}

inline void Matrixf::postMult(const Matrixf& other)
{
	// brute force method requiring a copy
	//Matrix_implementation tmp(*this * other);
	// *this = tmp;

	// more efficient method just use a value_type[4] for temporary storage.
	value_type t[4];
	for(int row = 0; row<4; ++row)
	{
		t[0] = INNER_PRODUCT(*this, other, row, 0);
		t[1] = INNER_PRODUCT(*this, other, row, 1);
		t[2] = INNER_PRODUCT(*this, other, row, 2);
		t[3] = INNER_PRODUCT(*this, other, row, 3);
		SET_ROW(row, t[0], t[1], t[2], t[3])
	}
}

#else
inline void Matrixf::mult(const Matrixf &a, const Matrixf &b){
	if(&a==this)[[unlikely]]{
		postMult(a);
		return;
	}
	if(&b==this)[[unlikely]]{
		preMult(b);
		return;
	}

	auto b0_line = _mm_loadu_ps(b._mat[0]);
	auto b1_line = _mm_loadu_ps(b._mat[1]);
	auto b2_line = _mm_loadu_ps(b._mat[2]);
	auto b3_line = _mm_loadu_ps(b._mat[3]);

	__m128 a_line, r_line;

#define MULT_DATA(row) \
	a_line = _mm_set1_ps(a._mat[row][0]);\
	r_line = _mm_mul_ps(a_line, b0_line);\
	a_line = _mm_set1_ps(a._mat[row][1]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b1_line), r_line);\
	a_line = _mm_set1_ps(a._mat[row][2]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b2_line), r_line);\
	a_line = _mm_set1_ps(a._mat[row][3]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b3_line), r_line);\
	_mm_storeu_ps(_mat[row], r_line)

	MULT_DATA(0);
	MULT_DATA(1);
	MULT_DATA(2);
	MULT_DATA(3);

#undef MULT_DATA
}

inline void Matrixf::preMult(const Matrixf& a){
	auto b0_line = _mm_loadu_ps(_mat[0]);
	auto b1_line = _mm_loadu_ps(_mat[1]);
	auto b2_line = _mm_loadu_ps(_mat[2]);
	auto b3_line = _mm_loadu_ps(_mat[3]);

	__m128 a_line;
	__m128 r1, r2, r3, r4;

#define MULT_DATA(row, r) \
	a_line = _mm_set1_ps(a._mat[row][0]);\
	r = _mm_mul_ps(a_line, b0_line);\
	a_line = _mm_set1_ps(a._mat[row][1]);\
	r = _mm_add_ps(_mm_mul_ps(a_line, b1_line), r);\
	a_line = _mm_set1_ps(a._mat[row][2]);\
	r = _mm_add_ps(_mm_mul_ps(a_line, b2_line), r);\
	a_line = _mm_set1_ps(a._mat[row][3]);\
	r = _mm_add_ps(_mm_mul_ps(a_line, b3_line), r)

	MULT_DATA(0, r1);
	MULT_DATA(1, r2);
	MULT_DATA(2, r3);
	MULT_DATA(3, r4);

#undef MULT_DATA

	_mm_storeu_ps(_mat[0], r1);
	_mm_storeu_ps(_mat[1], r2);
	_mm_storeu_ps(_mat[2], r3);
	_mm_storeu_ps(_mat[3], r4);
}

inline void Matrixf::postMult(const Matrixf& b){
	auto b0_line = _mm_loadu_ps(b._mat[0]);
	auto b1_line = _mm_loadu_ps(b._mat[1]);
	auto b2_line = _mm_loadu_ps(b._mat[2]);
	auto b3_line = _mm_loadu_ps(b._mat[3]);

	__m128 a_line, r_line;

#define MULT_DATA(row) \
	a_line = _mm_set1_ps(_mat[row][0]);\
	r_line = _mm_mul_ps(a_line, b0_line);\
	a_line = _mm_set1_ps(_mat[row][1]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b1_line), r_line);\
	a_line = _mm_set1_ps(_mat[row][2]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b2_line), r_line);\
	a_line = _mm_set1_ps(_mat[row][3]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b3_line), r_line);\
	_mm_storeu_ps(_mat[row], r_line)

	MULT_DATA(0);
	MULT_DATA(1);
	MULT_DATA(2);
	MULT_DATA(3);

#undef MULT_DATA
}
#endif

inline void Matrixf::multSSE(const Matrixf &a, const Matrixf &b)
{
    if (&a==this)[[unlikely]]
    {
        postMultSSE(a);
        return;
    }
    if (&b==this)[[unlikely]]
    {
        preMultSSE(b);
        return;
    }
	
	auto b0_line = _mm_load_ps(b._mat[0]);
	auto b1_line = _mm_load_ps(b._mat[1]);
	auto b2_line = _mm_load_ps(b._mat[2]);
	auto b3_line = _mm_load_ps(b._mat[3]);

	__m128 a_line, r_line;

#define MULT_DATA(row) \
	a_line = _mm_set1_ps(a._mat[row][0]);\
	r_line = _mm_mul_ps(a_line, b0_line);\
	a_line = _mm_set1_ps(a._mat[row][1]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b1_line), r_line);\
	a_line = _mm_set1_ps(a._mat[row][2]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b2_line), r_line);\
	a_line = _mm_set1_ps(a._mat[row][3]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b3_line), r_line);\
	_mm_store_ps(_mat[row], r_line)

	MULT_DATA(0);
	MULT_DATA(1);
	MULT_DATA(2);
	MULT_DATA(3);

#undef MULT_DATA
}

inline void Matrixf::preMultSSE( const Matrixf& a )
{
	auto b0_line = _mm_load_ps(_mat[0]);
	auto b1_line = _mm_load_ps(_mat[1]);
	auto b2_line = _mm_load_ps(_mat[2]);
	auto b3_line = _mm_load_ps(_mat[3]);
	
	__m128 a_line;
	__m128 r1, r2, r3, r4;

#define MULT_DATA(row, r) \
	a_line = _mm_set1_ps(a._mat[row][0]);\
	r = _mm_mul_ps(a_line, b0_line);\
	a_line = _mm_set1_ps(a._mat[row][1]);\
	r = _mm_add_ps(_mm_mul_ps(a_line, b1_line), r);\
	a_line = _mm_set1_ps(a._mat[row][2]);\
	r = _mm_add_ps(_mm_mul_ps(a_line, b2_line), r);\
	a_line = _mm_set1_ps(a._mat[row][3]);\
	r = _mm_add_ps(_mm_mul_ps(a_line, b3_line), r)
	
	MULT_DATA(0, r1);
	MULT_DATA(1, r2);
	MULT_DATA(2, r3);
	MULT_DATA(3, r4);

#undef MULT_DATA

	_mm_store_ps(_mat[0], r1);
	_mm_store_ps(_mat[1], r2);
	_mm_store_ps(_mat[2], r3);
	_mm_store_ps(_mat[3], r4);
}

inline void Matrixf::postMultSSE(const Matrixf& b)
{
	auto b0_line = _mm_load_ps(b._mat[0]);
	auto b1_line = _mm_load_ps(b._mat[1]);
	auto b2_line = _mm_load_ps(b._mat[2]);
	auto b3_line = _mm_load_ps(b._mat[3]);
	
	__m128 a_line, r_line;

#define MULT_DATA(row) \
	a_line = _mm_set1_ps(_mat[row][0]);\
	r_line = _mm_mul_ps(a_line, b0_line);\
	a_line = _mm_set1_ps(_mat[row][1]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b1_line), r_line);\
	a_line = _mm_set1_ps(_mat[row][2]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b2_line), r_line);\
	a_line = _mm_set1_ps(_mat[row][3]);\
	r_line = _mm_add_ps(_mm_mul_ps(a_line, b3_line), r_line);\
	_mm_store_ps(_mat[row], r_line)

	MULT_DATA(0);
	MULT_DATA(1);
	MULT_DATA(2);
	MULT_DATA(3);

#undef MULT_DATA
}

inline void Matrixf::operator *= (const value_type v)
{
	auto b0_line = _mm_load_ps(_mat[0]);
	auto b1_line = _mm_load_ps(_mat[1]);
	auto b2_line = _mm_load_ps(_mat[2]);
	auto b3_line = _mm_load_ps(_mat[3]);

	const auto v_line = _mm_set1_ps(v);
	
	_mm_store_ps(_mat[0], _mm_mul_ps(b0_line, v_line));
	_mm_store_ps(_mat[1], _mm_mul_ps(b1_line, v_line));
	_mm_store_ps(_mat[2], _mm_mul_ps(b2_line, v_line));
	_mm_store_ps(_mat[3], _mm_mul_ps(b3_line, v_line));
}

inline void Matrixf::invert_4x3(const Matrixf& mat){
	if(&mat==this)[[unlikely]]{
		Matrixf tm(mat);
		invert_4x3(tm);
		return;
	}

	value_type r00, r01, r02,
		r10, r11, r12,
		r20, r21, r22;
	// Copy rotation components directly into registers for speed
	r00 = mat._mat[0][0]; r01 = mat._mat[0][1]; r02 = mat._mat[0][2];
	r10 = mat._mat[1][0]; r11 = mat._mat[1][1]; r12 = mat._mat[1][2];
	r20 = mat._mat[2][0]; r21 = mat._mat[2][1]; r22 = mat._mat[2][2];

	// Partially compute inverse of rot
	_mat[0][0] = r11*r22 - r12*r21;
	_mat[0][1] = r02*r21 - r01*r22;
	_mat[0][2] = r01*r12 - r02*r11;

	// Compute determinant of rot from 3 elements just computed
	value_type one_over_det = 1.0/(r00*_mat[0][0] + r10*_mat[0][1] + r20*_mat[0][2]);
	r00 *= one_over_det; r10 *= one_over_det; r20 *= one_over_det;  // Saves on later computations

	  // Finish computing inverse of rot
	_mat[0][0] *= one_over_det;
	_mat[0][1] *= one_over_det;
	_mat[0][2] *= one_over_det;
	_mat[0][3] = 0.0;
	_mat[1][0] = r12*r20 - r10*r22; // Have already been divided by det
	_mat[1][1] = r00*r22 - r02*r20; // same
	_mat[1][2] = r02*r10 - r00*r12; // same
	_mat[1][3] = 0.0;
	_mat[2][0] = r10*r21 - r11*r20; // Have already been divided by det
	_mat[2][1] = r01*r20 - r00*r21; // same
	_mat[2][2] = r00*r11 - r01*r10; // same
	_mat[2][3] = 0.0;
	_mat[3][3] = 1.0;

	// We no longer need the rxx or det variables anymore, so we can reuse them for whatever we want.  But we will still rename them for the sake of clarity.

#define d r22
	d = mat._mat[3][3];

	if(osg::square(d-1.0) > 1.0e-6)  // Involves perspective, so we must
	{                       // compute the full inverse

		Matrixf TPinv;
		_mat[3][0] = _mat[3][1] = _mat[3][2] = 0.0;

#define px r00
#define py r01
#define pz r02
#define one_over_s  one_over_det
#define a  r10
#define b  r11
#define c  r12

		a = mat._mat[0][3]; b = mat._mat[1][3]; c = mat._mat[2][3];
		px = _mat[0][0]*a + _mat[0][1]*b + _mat[0][2]*c;
		py = _mat[1][0]*a + _mat[1][1]*b + _mat[1][2]*c;
		pz = _mat[2][0]*a + _mat[2][1]*b + _mat[2][2]*c;

#undef a
#undef b
#undef c
#define tx r10
#define ty r11
#define tz r12

		tx = mat._mat[3][0]; ty = mat._mat[3][1]; tz = mat._mat[3][2];
		one_over_s = 1.0/(d - (tx*px + ty*py + tz*pz));

		tx *= one_over_s; ty *= one_over_s; tz *= one_over_s;  // Reduces number of calculations later on

		// Compute inverse of trans*corr
		TPinv._mat[0][0] = tx*px + 1.0;
		TPinv._mat[0][1] = ty*px;
		TPinv._mat[0][2] = tz*px;
		TPinv._mat[0][3] = -px * one_over_s;
		TPinv._mat[1][0] = tx*py;
		TPinv._mat[1][1] = ty*py + 1.0;
		TPinv._mat[1][2] = tz*py;
		TPinv._mat[1][3] = -py * one_over_s;
		TPinv._mat[2][0] = tx*pz;
		TPinv._mat[2][1] = ty*pz;
		TPinv._mat[2][2] = tz*pz + 1.0;
		TPinv._mat[2][3] = -pz * one_over_s;
		TPinv._mat[3][0] = -tx;
		TPinv._mat[3][1] = -ty;
		TPinv._mat[3][2] = -tz;
		TPinv._mat[3][3] = one_over_s;

		preMult(TPinv); // Finish computing full inverse of mat

#undef px
#undef py
#undef pz
#undef one_over_s
#undef d
	} else // Rightmost column is [0; 0; 0; 1] so it can be ignored
	{
		tx = mat._mat[3][0]; ty = mat._mat[3][1]; tz = mat._mat[3][2];

		// Compute translation components of mat'
		_mat[3][0] = -(tx*_mat[0][0] + ty*_mat[1][0] + tz*_mat[2][0]);
		_mat[3][1] = -(tx*_mat[0][1] + ty*_mat[1][1] + tz*_mat[2][1]);
		_mat[3][2] = -(tx*_mat[0][2] + ty*_mat[1][2] + tz*_mat[2][2]);

#undef tx
#undef ty
#undef tz
	}
}

/// From https://lxjk.github.io/2017/09/03/Fast-4x4-Matrix-Inverse-with-SSE-SIMD-Explained.html
void Matrixf::invertTransformsSSE(const Matrixf& mat){
	if(&mat==this)[[unlikely]]{
		Matrixf tm(mat);
		invertTransformsSSE(tm);
		return;
	}

#define MakeShuffleMask(x,y,z,w)           (x | (y<<2) | (z<<4) | (w<<6))

// vec(0, 1, 2, 3) -> (vec[x], vec[y], vec[z], vec[w])
#define VecSwizzleMask(vec, mask)          _mm_castsi128_ps(_mm_shuffle_epi32(_mm_castps_si128(vec), mask))
#define VecSwizzle(vec, x, y, z, w)        VecSwizzleMask(vec, MakeShuffleMask(x,y,z,w))
#define VecSwizzle1(vec, x)                VecSwizzleMask(vec, MakeShuffleMask(x,x,x,x))
// special swizzle
#define VecSwizzle_0022(vec)               _mm_moveldup_ps(vec)
#define VecSwizzle_1133(vec)               _mm_movehdup_ps(vec)

// return (vec1[x], vec1[y], vec2[z], vec2[w])
#define VecShuffle(vec1, vec2, x,y,z,w)    _mm_shuffle_ps(vec1, vec2, MakeShuffleMask(x,y,z,w))
// special shuffle
#define VecShuffle_0101(vec1, vec2)        _mm_movelh_ps(vec1, vec2)
#define VecShuffle_2323(vec1, vec2)        _mm_movehl_ps(vec2, vec1)
#define SMALL_NUMBER		(1.e-8f)

	__m128 inM[4];
	__m128 outM[4];

	inM[0] = _mm_loadu_ps(mat._mat[0]);
	inM[1] = _mm_loadu_ps(mat._mat[1]);
	inM[2] = _mm_loadu_ps(mat._mat[2]);
	inM[3] = _mm_loadu_ps(mat._mat[3]);
	
	__m128 t0 = VecShuffle_0101(inM[0], inM[1]); // 00, 01, 10, 11
	__m128 t1 = VecShuffle_2323(inM[0], inM[1]); // 02, 03, 12, 13
	outM[0] = VecShuffle(t0, inM[2], 0, 2, 0, 3); // 00, 10, 20, 23(=0)
	outM[1] = VecShuffle(t0, inM[2], 1, 3, 1, 3); // 01, 11, 21, 23(=0)
	outM[2] = VecShuffle(t1, inM[2], 0, 2, 2, 3); // 02, 12, 22, 23(=0)

	// (SizeSqr(mVec[0]), SizeSqr(mVec[1]), SizeSqr(mVec[2]), 1)
	__m128 sizeSqr;
	sizeSqr = _mm_mul_ps(outM[0], outM[0]);
	sizeSqr = _mm_add_ps(sizeSqr, _mm_mul_ps(outM[1], outM[1]));
	sizeSqr = _mm_add_ps(sizeSqr, _mm_mul_ps(outM[2], outM[2]));

// disable this line for clang static analyzer, because msvs specific
#ifndef CSA_MODE
	sizeSqr.m128_f32[3] = 1;
#endif
// disable this line for clang static analyzer, because msvs specific

	__m128 one = _mm_set1_ps(1.f);
	__m128 rSizeSqr = _mm_div_ps(one, sizeSqr);

	outM[0] = _mm_mul_ps(outM[0], rSizeSqr);
	outM[1] = _mm_mul_ps(outM[1], rSizeSqr);
	outM[2] = _mm_mul_ps(outM[2], rSizeSqr);

	// last line
	outM[3] = _mm_mul_ps(outM[0], VecSwizzle1(inM[3], 0));
	outM[3] = _mm_add_ps(outM[3], _mm_mul_ps(outM[1], VecSwizzle1(inM[3], 1)));
	outM[3] = _mm_add_ps(outM[3], _mm_mul_ps(outM[2], VecSwizzle1(inM[3], 2)));
	outM[3] = _mm_sub_ps(_mm_setr_ps(0.f, 0.f, 0.f, 1.f), outM[3]);

	_mm_store_ps(_mat[0], outM[0]);
	_mm_store_ps(_mat[1], outM[1]);
	_mm_store_ps(_mat[2], outM[2]);
	_mm_store_ps(_mat[3], outM[3]);
#undef MakeShuffleMask
#undef VecSwizzleMask
#undef VecSwizzle
#undef VecSwizzle1
#undef VecSwizzle_0022
#undef VecSwizzle_1133
#undef VecShuffle
#undef VecShuffle_0101
#undef VecShuffle_2323
#undef SMALL_NUMBER
}
	
}
