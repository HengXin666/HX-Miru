# Horizontal-plane subset of the SADIE II D1 (Neumann KU100) HRIR set, every 5 degrees at 0 elevation:
# the only directions sofalizer looks up for 2.0 to 7.1 bed layouts (all at 0 elevation)
import netCDF4 as nc, numpy as np, sys
src = nc.Dataset(sys.argv[1]); dst = nc.Dataset(sys.argv[2], 'w', format='NETCDF4')
sp = src['SourcePosition'][:]
az = np.round(sp[:, 0], 3); el = sp[:, 1]
keep = np.where((np.abs(el) < 1e-6) & (np.isclose(np.mod(az, 5), 0) | np.isclose(np.mod(az, 5), 5)))[0]
# one per azimuth
seen = {}; 
for i in keep:
    a = int(round(az[i])) % 360
    seen.setdefault(a, i)
keep = np.array([seen[a] for a in sorted(seen)])
print('kept', len(keep))
for k in src.ncattrs():
    v = src.getncattr(k)
    if k == 'Comment':
        v = ('Horizontal-plane subset (0 deg elevation, every 5 deg azimuth, %d positions) of the SADIE II D1 '
             '(Neumann KU100) 48 kHz 256-tap HRIRs, made for HX-MiteMite by reducing the original file. Original comment: ' % len(keep)) + v
    if k == 'DateModified': v = '2026-12-28 00:00:00'
    if k == 'NCProperties': continue
    dst.setncattr(k, v)
for n, d in src.dimensions.items():
    dst.createDimension(n, len(keep) if n == 'M' else (len(d) if not d.isunlimited() else None))
for n, v in src.variables.items():
    o = dst.createVariable(n, v.dtype, v.dimensions, zlib=True, complevel=9, shuffle=True)
    for a in v.ncattrs(): o.setncattr(a, v.getncattr(a))
    data = v[:]
    if v.dimensions and v.dimensions[0] == 'M': data = data[keep]
    o[:] = data
dst.close()
