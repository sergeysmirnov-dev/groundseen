# SPDX-FileCopyrightText: 2026 Sergey Smirnov
# SPDX-License-Identifier: GPL-3.0-or-later

"""Writes tests/data/red_finder.onnx, a stand-in for the model that finds people.

It has the same inputs and outputs as RF-DETR, but it finds red squares, so a test knows exactly what
has to be found. Needs the package onnx.
"""

from pathlib import Path

import numpy as np
from onnx import TensorProto, checker, helper, numpy_helper, save

SIZE = 384
CELLS = 16  # in a row; every cell of the picture is one guess


def main():
    middle = (np.arange(CELLS) + 0.5) / CELLS
    y, x = np.meshgrid(middle, middle, indexing='ij')
    boxes = np.stack([x.ravel(), y.ravel(), np.full(CELLS**2, 1 / CELLS), np.full(CELLS**2, 1 / CELLS)], axis=1)
    constants = {
        'boxes': boxes[None].astype(np.float32),
        # Red minus green, much of it is a person. The first kind of thing never wins.
        'weights': np.array([[[[0]], [[0]], [[0]]], [[[2]], [[-2]], [[0]]]], np.float32),
        'bias': np.array([-10, -4], np.float32),
        'rows': np.array([1, 2, CELLS**2], np.int64),
    }
    cell = SIZE // CELLS
    nodes = [
        helper.make_node('AveragePool', ['pixel_values'], ['means'], kernel_shape=[cell, cell], strides=[cell, cell]),
        helper.make_node('Conv', ['means', 'weights', 'bias'], ['kinds']),
        helper.make_node('Reshape', ['kinds', 'rows'], ['flat']),
        helper.make_node('Transpose', ['flat'], ['logits'], perm=[0, 2, 1]),
        helper.make_node('Identity', ['boxes'], ['pred_boxes']),
    ]
    graph = helper.make_graph(
        nodes, 'red_finder',
        [helper.make_tensor_value_info('pixel_values', TensorProto.FLOAT, [1, 3, SIZE, SIZE])],
        [helper.make_tensor_value_info('pred_boxes', TensorProto.FLOAT, [1, CELLS**2, 4]),
         helper.make_tensor_value_info('logits', TensorProto.FLOAT, [1, CELLS**2, 2])],
        [numpy_helper.from_array(value, name) for name, value in constants.items()])
    model = helper.make_model(graph, opset_imports=[helper.make_opsetid('', 17)], ir_version=8)
    checker.check_model(model)
    save(model, Path(__file__).parent.parent / 'tests' / 'data' / 'red_finder.onnx')


if __name__ == '__main__':
    main()
