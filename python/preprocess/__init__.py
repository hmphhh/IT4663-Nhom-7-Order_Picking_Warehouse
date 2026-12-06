"""Tiền xử lý rút gọn chính xác: cắt trần Q, kệ bắt buộc, loại kệ vô dụng không phải đường tắt."""

from .reduce import PreprocessResult, preprocess, reduced_instance

__all__ = ["PreprocessResult", "preprocess", "reduced_instance"]
