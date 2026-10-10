// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Eigen scalar types that wrap the SIMD registers of \c simd.h.
///
/// Each scalar holds one SIMD register. An Eigen matrix of these scalars processes \c OCUDU_SIMD_CF_SIZE independent
/// matrices, one per SIMD lane, with every Eigen coefficient operation becoming one SIMD operation.
///
/// The 4x4 matrix inverse of these scalars is specialized to use 2x2 blocks instead of Eigen's generic cofactor
/// expansion.

#pragma once

#include "ocudu/ocuduvec/simd.h"
#include <eigen3/Eigen/LU>

#if OCUDU_SIMD_CF_SIZE

namespace ocudu {

/// Eigen real scalar holding one real SIMD register.
struct eigen_simd_f {
  /// Default constructor. The register is left uninitialized.
  eigen_simd_f() = default;
  /// Broadcasts a real value to all the lanes.
  eigen_simd_f(float value) : v(ocudu_simd_f_set1(value)) {}
  /// Broadcasts an integer value to all the lanes.
  eigen_simd_f(int value) : v(ocudu_simd_f_set1(static_cast<float>(value))) {}
  /// Wraps a real SIMD register.
  eigen_simd_f(simd_f_t value) : v(value) {}

  eigen_simd_f& operator+=(eigen_simd_f other)
  {
    v = ocudu_simd_f_add(v, other.v);
    return *this;
  }
  eigen_simd_f& operator-=(eigen_simd_f other)
  {
    v = ocudu_simd_f_sub(v, other.v);
    return *this;
  }
  eigen_simd_f& operator*=(eigen_simd_f other)
  {
    v = ocudu_simd_f_mul(v, other.v);
    return *this;
  }

  /// Wrapped register.
  simd_f_t v;
};

inline eigen_simd_f operator+(eigen_simd_f a, eigen_simd_f b)
{
  return ocudu_simd_f_add(a.v, b.v);
}
inline eigen_simd_f operator-(eigen_simd_f a, eigen_simd_f b)
{
  return ocudu_simd_f_sub(a.v, b.v);
}
inline eigen_simd_f operator*(eigen_simd_f a, eigen_simd_f b)
{
  return ocudu_simd_f_mul(a.v, b.v);
}
inline eigen_simd_f operator/(eigen_simd_f a, eigen_simd_f b)
{
  return ocudu_simd_f_mul(a.v, ocudu_simd_f_precise_rcp(b.v));
}
inline eigen_simd_f operator-(eigen_simd_f a)
{
  return ocudu_simd_f_neg(a.v);
}

/// Eigen complex scalar holding one complex SIMD register.
struct eigen_simd_cf {
  /// Default constructor. The register is left uninitialized.
  eigen_simd_cf() = default;
  /// Broadcasts a real value to all the lanes.
  eigen_simd_cf(float value) : v(ocudu_simd_cf_set1(cf_t(value, 0.0F))) {}
  /// Broadcasts an integer value to all the lanes.
  eigen_simd_cf(int value) : v(ocudu_simd_cf_set1(cf_t(static_cast<float>(value), 0.0F))) {}
  /// Broadcasts a complex value to all the lanes.
  eigen_simd_cf(cf_t value) : v(ocudu_simd_cf_set1(value)) {}
  /// Promotes a real register to complex with a zero imaginary part.
  eigen_simd_cf(eigen_simd_f value)
  {
#ifdef __ARM_NEON
    v.val[0] = value.v;
    v.val[1] = ocudu_simd_f_zero();
#else
    v.re = value.v;
    v.im = ocudu_simd_f_zero();
#endif
  }
  /// Wraps a complex SIMD register.
  eigen_simd_cf(simd_cf_t value) : v(value) {}

  /// Returns the real part.
  eigen_simd_f real() const { return ocudu_simd_cf_re(v); }
  /// Returns the imaginary part.
  eigen_simd_f imag() const { return ocudu_simd_cf_im(v); }

  eigen_simd_cf& operator+=(eigen_simd_cf other)
  {
    v += other.v;
    return *this;
  }
  eigen_simd_cf& operator-=(eigen_simd_cf other)
  {
    v -= other.v;
    return *this;
  }
  eigen_simd_cf& operator*=(eigen_simd_cf other)
  {
    v *= other.v;
    return *this;
  }
  eigen_simd_cf& operator*=(eigen_simd_f other)
  {
    v *= other.v;
    return *this;
  }

  /// Wrapped register.
  simd_cf_t v;
};

inline eigen_simd_cf operator+(eigen_simd_cf a, eigen_simd_cf b)
{
  return a.v + b.v;
}
inline eigen_simd_cf operator-(eigen_simd_cf a, eigen_simd_cf b)
{
  return a.v - b.v;
}
inline eigen_simd_cf operator*(eigen_simd_cf a, eigen_simd_cf b)
{
  return a.v * b.v;
}
inline eigen_simd_cf operator*(eigen_simd_cf a, eigen_simd_f b)
{
  return a.v * b.v;
}
inline eigen_simd_cf operator*(eigen_simd_f a, eigen_simd_cf b)
{
  return b.v * a.v;
}
inline eigen_simd_cf operator/(eigen_simd_cf a, eigen_simd_f b)
{
  return a.v * ocudu_simd_f_precise_rcp(b.v);
}
inline eigen_simd_cf operator/(eigen_simd_cf a, eigen_simd_cf b)
{
  // a / b = a * conj(b) / |b|^2.
  return ocudu_simd_cf_conjprod(a.v, b.v) * ocudu_simd_f_precise_rcp(ocudu_simd_cf_norm_sq(b.v));
}
inline eigen_simd_cf operator-(eigen_simd_cf a)
{
  return -a.v;
}
inline eigen_simd_cf& operator/=(eigen_simd_cf& a, eigen_simd_cf b)
{
  a = a / b;
  return a;
}

/// Returns the complex conjugate. Found by Eigen through argument-dependent lookup.
inline eigen_simd_cf conj(eigen_simd_cf a)
{
  return ocudu_simd_cf_conj(a.v);
}
/// Returns the real part. Found by Eigen through argument-dependent lookup.
inline eigen_simd_f real(eigen_simd_cf a)
{
  return a.real();
}
/// Returns the imaginary part. Found by Eigen through argument-dependent lookup.
inline eigen_simd_f imag(eigen_simd_cf a)
{
  return a.imag();
}
/// Returns the squared modulus.
inline eigen_simd_f abs2(eigen_simd_cf a)
{
  return ocudu_simd_cf_norm_sq(a.v);
}

} // namespace ocudu

namespace Eigen {

template <>
struct NumTraits<ocudu::eigen_simd_f> : GenericNumTraits<float> {
  using Real       = ocudu::eigen_simd_f;
  using NonInteger = ocudu::eigen_simd_f;
  using Nested     = ocudu::eigen_simd_f;
  using Literal    = ocudu::eigen_simd_f;
  enum {
    IsComplex             = 0,
    IsInteger             = 0,
    IsSigned              = 1,
    RequireInitialization = 0,
    ReadCost              = 1,
    AddCost               = 1,
    MulCost               = 1,
  };
};

template <>
struct NumTraits<ocudu::eigen_simd_cf> : GenericNumTraits<float> {
  using Real       = ocudu::eigen_simd_f;
  using NonInteger = ocudu::eigen_simd_cf;
  using Nested     = ocudu::eigen_simd_cf;
  using Literal    = ocudu::eigen_simd_cf;
  enum {
    IsComplex             = 1,
    IsInteger             = 0,
    IsSigned              = 1,
    RequireInitialization = 0,
    ReadCost              = 2,
    AddCost               = 2,
    MulCost               = 6,
  };
};

template <typename BinaryOp>
struct ScalarBinaryOpTraits<ocudu::eigen_simd_cf, ocudu::eigen_simd_f, BinaryOp> {
  using ReturnType = ocudu::eigen_simd_cf;
};

template <typename BinaryOp>
struct ScalarBinaryOpTraits<ocudu::eigen_simd_f, ocudu::eigen_simd_cf, BinaryOp> {
  using ReturnType = ocudu::eigen_simd_cf;
};

namespace internal {

/// \brief 4x4 matrix inverse by 2x2 blocks.
///
/// With the input partitioned as \f$\begin{bmatrix} A & B \\ C & D \end{bmatrix}\f$ and the Schur complement
/// \f$S = D - C A^{-1} B\f$, the inverse is
/// \f$\begin{bmatrix} A^{-1} + A^{-1} B S^{-1} C A^{-1} & -A^{-1} B S^{-1} \\ -S^{-1} C A^{-1} & S^{-1}
/// \end{bmatrix}\f$.
///
/// The block products share terms, so the inverse takes 48 complex products and two complex reciprocals instead of the
/// 144 products and 16 divisions of the cofactor expansion.
///
/// \remark The method does not pivot. A singular \f$A\f$ yields non-finite results even if the whole matrix is
/// invertible. \f$A\f$ is never singular for a positive definite matrix, such as a regularized Gram matrix.
template <typename MatrixType, typename ResultType>
struct compute_inverse_size4<Architecture::Target, ocudu::eigen_simd_cf, MatrixType, ResultType> {
  static void run(const MatrixType& matrix, ResultType& result)
  {
    using block_type = Matrix<ocudu::eigen_simd_cf, 2, 2>;

    block_type A = matrix.template topLeftCorner<2, 2>();
    block_type B = matrix.template topRightCorner<2, 2>();
    block_type C = matrix.template bottomLeftCorner<2, 2>();
    block_type D = matrix.template bottomRightCorner<2, 2>();

    block_type A_inv     = A.inverse();
    block_type A_inv_B   = A_inv.lazyProduct(B);
    block_type C_A_inv   = C.lazyProduct(A_inv);
    block_type S_inv     = (D - C.lazyProduct(A_inv_B)).inverse();
    block_type top_right = -A_inv_B.lazyProduct(S_inv);

    result.template topLeftCorner<2, 2>()     = A_inv - top_right.lazyProduct(C_A_inv);
    result.template topRightCorner<2, 2>()    = top_right;
    result.template bottomLeftCorner<2, 2>()  = -S_inv.lazyProduct(C_A_inv);
    result.template bottomRightCorner<2, 2>() = S_inv;
  }
};

} // namespace internal

} // namespace Eigen

namespace ocudu {

/// \brief Returns the inverse of a square matrix of SIMD scalars.
///
/// Sizes up to four use the Eigen fixed-size inverse. Larger sizes, for which Eigen pivots on comparisons that are not
/// defined for SIMD scalars, are inverted by blocks around the leading 4x4 block \f$A\f$ through the Schur complement,
/// as \c compute_inverse_size4 does with 2x2 blocks.
///
/// \remark The method does not pivot. A singular \f$A\f$ yields non-finite results even if the whole matrix is
/// invertible. \f$A\f$ is never singular for a positive definite matrix, such as a regularized Gram matrix.
template <int N>
Eigen::Matrix<eigen_simd_cf, N, N> simd_matrix_inverse(const Eigen::Matrix<eigen_simd_cf, N, N>& matrix)
{
  if constexpr (N <= 4) {
    return matrix.inverse();
  } else {
    static constexpr int M = N - 4;
    using a_type           = Eigen::Matrix<eigen_simd_cf, 4, 4>;
    using b_type           = Eigen::Matrix<eigen_simd_cf, 4, M>;
    using c_type           = Eigen::Matrix<eigen_simd_cf, M, 4>;
    using d_type           = Eigen::Matrix<eigen_simd_cf, M, M>;

    a_type A = matrix.template topLeftCorner<4, 4>();
    b_type B = matrix.template topRightCorner<4, M>();
    c_type C = matrix.template bottomLeftCorner<M, 4>();
    d_type D = matrix.template bottomRightCorner<M, M>();

    a_type A_inv     = A.inverse();
    b_type A_inv_B   = A_inv.lazyProduct(B);
    c_type C_A_inv   = C.lazyProduct(A_inv);
    d_type S         = D - C.lazyProduct(A_inv_B);
    d_type S_inv     = simd_matrix_inverse(S);
    b_type top_right = -A_inv_B.lazyProduct(S_inv);

    Eigen::Matrix<eigen_simd_cf, N, N> result;
    result.template topLeftCorner<4, 4>()     = A_inv - top_right.lazyProduct(C_A_inv);
    result.template topRightCorner<4, M>()    = top_right;
    result.template bottomLeftCorner<M, 4>()  = -S_inv.lazyProduct(C_A_inv);
    result.template bottomRightCorner<M, M>() = S_inv;
    return result;
  }
}

} // namespace ocudu

#endif // OCUDU_SIMD_CF_SIZE
