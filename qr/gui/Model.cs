// The model part of Equipment Tracker: reads STL and OBJ files, lays them flat, and writes the .eqp files that QRTracker and the
// layer read. Same steps as qr/cutout-maker. SPDX-License-Identifier: GPL-3.0-only
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

// A model as it stands on the desk: x right, y up, z towards you, metres, around its own middle. Nine numbers for each triangle.
class Model
{
	public const int MaxTriangles = 6000;
	public int Slot;                 // 1 to 8
	public string Name = "";
	public string Unit = "mm";       // what one unit of the original file was taken for
	public float Margin = 0.015f;
	public float[] V = new float[0];
	public float[] Start = { 0, -0.45f, -0.5f }; // where its cutout appears before it is found
	float codeSize = 0.08f;

	public static readonly string[] Units = { "mm", "cm", "m", "inch" };
	public static double UnitSize(string u) { return u == "cm" ? 0.01 : u == "m" ? 1 : u == "inch" ? 0.0254 : 0.001; }

	public int Triangles { get { return V.Length / 9; } }

	public void Bounds(out float[] lo, out float[] hi) { Bounds(V, out lo, out hi); }
	static void Bounds(float[] v, out float[] lo, out float[] hi)
	{
		lo = new[] { 1e30f, 1e30f, 1e30f };
		hi = new[] { -1e30f, -1e30f, -1e30f };
		for (int i = 0; i < v.Length; ++i)
		{
			int a = i % 3;
			if (v[i] < lo[a]) lo[a] = v[i];
			if (v[i] > hi[a]) hi[a] = v[i];
		}
	}
	// Wide, high, deep, in centimetres
	public float[] SizeCm()
	{
		float[] lo, hi;
		Bounds(out lo, out hi);
		return new[] { 100 * (hi[0] - lo[0]), 100 * (hi[1] - lo[1]), 100 * (hi[2] - lo[2]) };
	}

	// ---- Reading a 3D file ----
	public static Model Import(string path)
	{
		float[] t = path.EndsWith(".obj", StringComparison.OrdinalIgnoreCase) ? ReadObj(path) : ReadStl(path);
		if (t.Length < 9) throw new Exception("no surfaces were found in this file");
		foreach (float f in t) if (float.IsNaN(f) || float.IsInfinity(f)) throw new Exception("the file has invalid numbers in it");
		float[] lo, hi;
		Bounds(t, out lo, out hi);
		float big = Math.Max(hi[0] - lo[0], Math.Max(hi[1] - lo[1], hi[2] - lo[2]));
		if (!(big > 0)) throw new Exception("the model has no size");
		for (int i = 0; i < t.Length; ++i) t[i] -= (lo[i % 3] + hi[i % 3]) / 2;
		var m = new Model();
		m.Name = Path.GetFileNameWithoutExtension(path);
		m.Unit = big > 8 ? "mm" : "m"; // nearly every scanner and CAD program uses millimetres
		m.V = Simplify(t, big);
		m.Scale(UnitSize(m.Unit));
		m.StandUp();
		return m;
	}

	static float[] ReadStl(string path)
	{
		byte[] b = File.ReadAllBytes(path);
		long n = b.Length >= 84 ? BitConverter.ToUInt32(b, 80) : 0;
		if (n > 0 && 84 + n * 50 <= b.Length)
		{
			var o = new float[n * 9];
			for (long i = 0; i < n; ++i) Buffer.BlockCopy(b, (int)(84 + i * 50 + 12), o, (int)(i * 36), 36);
			return o;
		}
		var list = new List<float>();
		string[] w = Encoding.ASCII.GetString(b).Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
		for (int i = 0; i + 3 < w.Length; ++i)
			if (w[i] == "vertex") for (int k = 1; k <= 3; ++k) list.Add(Num(w[i + k]));
		if (list.Count % 9 != 0) list.RemoveRange(list.Count - list.Count % 9, list.Count % 9);
		return list.ToArray();
	}
	static float Num(string s)
	{
		float f;
		if (!float.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out f)) throw new Exception("the file is damaged or isn't a 3D model");
		return f;
	}
	static float[] ReadObj(string path)
	{
		var v = new List<float>();
		var o = new List<float>();
		foreach (string line in File.ReadLines(path))
		{
			string[] p = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
			if (p.Length < 4) continue;
			if (p[0] == "v") for (int k = 1; k <= 3; ++k) v.Add(Num(p[k]));
			if (p[0] != "f") continue;
			var ix = new List<int>();
			for (int k = 1; k < p.Length; ++k)
			{
				int i;
				if (!int.TryParse(p[k].Split('/')[0], NumberStyles.Integer, CultureInfo.InvariantCulture, out i)) continue;
				i = i < 0 ? v.Count / 3 + i : i - 1;
				if (i >= 0 && i < v.Count / 3) ix.Add(i);
			}
			for (int k = 2; k < ix.Count; ++k)
				foreach (int i in new[] { ix[0], ix[k - 1], ix[k] }) { o.Add(v[3 * i]); o.Add(v[3 * i + 1]); o.Add(v[3 * i + 2]); }
		}
		return o.ToArray();
	}

	// Joins corners that are close together until few enough triangles are left.
	static float[] Simplify(float[] t, float big)
	{
		for (double cell = big / 220.0; ; cell *= 1.35)
		{
			var ids = new Dictionary<long, int>();
			var sum = new List<double[]>();
			var seen = new HashSet<string>();
			var outIx = new List<int>();
			var c = new int[3];
			for (int i = 0; i < t.Length; i += 9)
			{
				for (int k = 0; k < 3; ++k)
				{
					int at = i + 3 * k;
					long h = 0;
					for (int a = 0; a < 3; ++a) h = h * 8192 + (long)Math.Floor(t[at + a] / cell) + 4096;
					int j;
					if (!ids.TryGetValue(h, out j)) { j = sum.Count; ids[h] = j; sum.Add(new double[4]); }
					double[] s = sum[j];
					s[0] += t[at]; s[1] += t[at + 1]; s[2] += t[at + 2]; s[3] += 1;
					c[k] = j;
				}
				if (c[0] == c[1] || c[1] == c[2] || c[0] == c[2]) continue;
				int lo = Math.Min(c[0], Math.Min(c[1], c[2])), hi = Math.Max(c[0], Math.Max(c[1], c[2]));
				if (seen.Add(lo + "," + (c[0] + c[1] + c[2] - lo - hi) + "," + hi)) outIx.AddRange(c);
			}
			if (outIx.Count / 3 > MaxTriangles) continue;
			var o = new float[outIx.Count * 3];
			for (int i = 0; i < outIx.Count; ++i)
			{
				double[] s = sum[outIx[i]];
				for (int a = 0; a < 3; ++a) o[3 * i + a] = (float)(s[a] / s[3]);
			}
			return o;
		}
	}

	// ---- Turning and sizing ----
	public void Scale(double k) { for (int i = 0; i < V.Length; ++i) V[i] = (float)(V[i] * k); }
	public void SetUnit(string u) { Scale(UnitSize(u) / UnitSize(Unit)); Unit = u; }
	// Quarter turns: forward is about x, sideways about z
	public void TipForward() { for (int i = 0; i < V.Length; i += 3) { float y = V[i + 1]; V[i + 1] = -V[i + 2]; V[i + 2] = y; } }
	public void TipSideways() { for (int i = 0; i < V.Length; i += 3) { float x = V[i]; V[i] = V[i + 1]; V[i + 1] = -x; } }

	// After importing: of the six ways a file can be turned, the one where most of its surface touches the desk
	void StandUp()
	{
		float[] from = V, best = V;
		double most = -1;
		for (int i = 0; i < 6; ++i)
		{
			V = (float[])from.Clone();
			if (i < 4) for (int k = 0; k < i; ++k) TipForward();
			else for (int k = 0; k < (i == 4 ? 1 : 3); ++k) TipSideways();
			double s;
			LayFlat(out s);
			if (s > most * 1.02) { most = s; best = V; }
		}
		V = best;
	}

	// Of all small tilts, the one where most of its surface touches the desk. Returns the angle in degrees.
	public double LayFlat() { double s; return LayFlat(out s); }
	double LayFlat(out double touching)
	{
		int n = Triangles;
		var p = new double[n * 4]; // middle and area
		for (int i = 0; i < n; ++i)
		{
			int o = 9 * i;
			double ex = V[o + 3] - V[o], ey = V[o + 4] - V[o + 1], ez = V[o + 5] - V[o + 2], gx = V[o + 6] - V[o], gy = V[o + 7] - V[o + 1], gz = V[o + 8] - V[o + 2];
			double cx = ey * gz - ez * gy, cy = ez * gx - ex * gz, cz = ex * gy - ey * gx;
			for (int a = 0; a < 3; ++a) p[4 * i + a] = (V[o + a] + V[o + 3 + a] + V[o + 6 + a]) / 3.0;
			p[4 * i + 3] = Math.Sqrt(cx * cx + cy * cy + cz * cz);
		}
		float[] sz = SizeCm();
		double band = Math.Max(sz[0], Math.Max(sz[1], sz[2])) / 100 * 0.012, best = -1, A = 0, B = 0;
		int skip = Math.Max(1, (n + 2999) / 3000);
		for (int a = -36; a <= 36; a += 2)
			for (int b = -36; b <= 36; b += 2)
			{
				double s = Touch(p, a, b, band, skip);
				if (s > best) { best = s; A = a; B = b; }
			}
		foreach (double st in new[] { 1, 0.5, 0.25 })
		{
			double a0 = A, b0 = B;
			best = -1;
			for (int i = -2; i <= 2; ++i)
				for (int j = -2; j <= 2; ++j)
				{
					double s = Touch(p, a0 + i * st, b0 + j * st, band, 1);
					if (s > best) { best = s; A = a0 + i * st; B = b0 + j * st; }
				}
		}
		touching = best;
		// Turn the found "down on the desk" direction upright
		double[] up = Up(A, B);
		double ang = Math.Acos(Math.Min(1, up[1])), len = Math.Sqrt(up[0] * up[0] + up[2] * up[2]);
		if (ang < 1e-6 || len < 1e-9) return 0;
		double ax = -up[2] / len, az = up[0] / len, cs = Math.Cos(ang), sn = Math.Sin(ang); // axis: up x y
		var r = new float[V.Length];
		for (int i = 0; i < V.Length; i += 3)
		{
			double x = V[i], y = V[i + 1], z = V[i + 2], d = (ax * x + az * z) * (1 - cs);
			r[i] = (float)(x * cs - az * y * sn + ax * d);
			r[i + 1] = (float)(y * cs + (az * x - ax * z) * sn);
			r[i + 2] = (float)(z * cs + ax * y * sn + az * d);
		}
		V = r;
		return ang * 180 / Math.PI;
	}
	static double[] Up(double a, double b)
	{
		a *= Math.PI / 180; b *= Math.PI / 180;
		return new[] { Math.Sin(b), Math.Cos(a) * Math.Cos(b), Math.Sin(a) * Math.Cos(b) };
	}
	static double Touch(double[] p, double a, double b, double band, int skip)
	{
		double[] n = Up(a, b);
		double lo = 1e9, s = 0;
		for (int i = 0; i < p.Length; i += 4 * skip) lo = Math.Min(lo, p[i] * n[0] + p[i + 1] * n[1] + p[i + 2] * n[2]);
		for (int i = 0; i < p.Length; i += 4 * skip)
		{
			double h = p[i] * n[0] + p[i + 1] * n[1] + p[i + 2] * n[2] - lo;
			if (h < band) s += p[i + 3] * (1 - h / band * 0.5);
		}
		return s;
	}

	// ---- placed_<slot>.eqp ----
	public static Model Load(string path)
	{
		byte[] b = File.ReadAllBytes(path);
		int n = b.Length >= 28 ? BitConverter.ToInt32(b, 24) : 0;
		if (n <= 0 || n > 40000 || b.Length < 28 + n * 36 || Encoding.ASCII.GetString(b, 0, 7) != "AVXREQ1") throw new Exception("not a model file");
		var m = new Model();
		m.Slot = BitConverter.ToInt32(b, 8) - 8;
		m.codeSize = BitConverter.ToSingle(b, 12);
		m.Margin = BitConverter.ToSingle(b, 16);
		m.V = new float[n * 9];
		Buffer.BlockCopy(b, 28, m.V, 0, n * 36);
		if (b.Length >= 40 + n * 36) Buffer.BlockCopy(b, 28 + n * 36, m.Start, 0, 12);
		return m;
	}
	public void Save(string path)
	{
		int n = Triangles;
		var b = new byte[40 + n * 36];
		Encoding.ASCII.GetBytes("AVXREQ1", 0, 7, b, 0);
		BitConverter.GetBytes(Slot + 8).CopyTo(b, 8);
		BitConverter.GetBytes(codeSize).CopyTo(b, 12);
		BitConverter.GetBytes(Margin).CopyTo(b, 16);
		BitConverter.GetBytes(24).CopyTo(b, 20);
		BitConverter.GetBytes(n).CopyTo(b, 24);
		Buffer.BlockCopy(V, 0, b, 28, n * 36);
		Buffer.BlockCopy(Start, 0, b, 28 + n * 36, 12);
		File.WriteAllBytes(path + ".new", b); // in one go, because the tracker and the game read it while running
		if (File.Exists(path)) File.Replace(path + ".new", path, null); else File.Move(path + ".new", path);
	}
}
