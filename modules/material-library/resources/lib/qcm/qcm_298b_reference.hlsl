// Complete value records and forward-used function declarations.
struct qcm_298b_state {
    float normal_x;
    float normal_y;
    float Cd_r;
    float Cd_g;
    float Cd_b;
    float E_r;
    float E_g;
    float E_b;
    float latent_side_r;
    float latent_side_g;
    float latent_side_b;
    float MFP_r;
    float MFP_g;
    float MFP_b;
    float F0;
    float base_weight;
    float roughness;
    float AO;
    float side_shape;
    float side_amount;
    float execution_presence;
    float retro;
    float extra_AO;
    float aux0;
    float aux1;
    float edge;
};
struct qcm_298b_edge { float value; bool valid;};
qcm_298b_state qcm_298b_state_make(float normal_x, float normal_y, float Cd_r, float Cd_g, float Cd_b, float E_r, float E_g, float E_b, float latent_side_r, float latent_side_g, float latent_side_b, float MFP_r, float MFP_g, float MFP_b, float F0, float base_weight, float roughness, float AO, float side_shape, float side_amount, float execution_presence, float retro, float extra_AO, float aux0, float aux1, float edge);
bool qcm_298b_finite(float x);
bool qcm_298b_finite3(float3 x);
qcm_298b_edge qcm_298b_edge_make(float value, bool valid);
qcm_298b_edge qcm_298b_base_edge(float height, uint4 r91);
qcm_298b_state qcm_298b_zero();
qcm_298b_state qcm_298b_local(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, uint4 r93);
qcm_298b_state qcm_298b_blend(qcm_298b_state previous, qcm_298b_state current, uint4 words, uint ordinal, float weight, float height_edge);
SurfaceLitAttributes qcm_298b_attributes(Surface s, qcm_298b_state a);
SurfaceLitAttributes qcm_298b_invalid(Surface s);
bool qcm_298b_state_finite(qcm_298b_state a);
// Own PS298b finite local/reference projection, not whole native lighting.
// requires: qcm_map_layers

qcm_298b_state qcm_298b_state_make(float normal_x, float normal_y, float Cd_r, float Cd_g, float Cd_b, float E_r, float E_g, float E_b, float latent_side_r, float latent_side_g, float latent_side_b, float MFP_r, float MFP_g, float MFP_b, float F0, float base_weight, float roughness, float AO, float side_shape, float side_amount, float execution_presence, float retro, float extra_AO, float aux0, float aux1, float edge) { qcm_298b_state result_struct = {normal_x, normal_y, Cd_r, Cd_g, Cd_b, E_r, E_g, E_b, latent_side_r, latent_side_g, latent_side_b, MFP_r, MFP_g, MFP_b, F0, base_weight, roughness, AO, side_shape, side_amount, execution_presence, retro, extra_AO, aux0, aux1, edge}; return result_struct; }

bool qcm_298b_finite(float x) {return (asuint(x)&0x7f800000u)!=0x7f800000u;}
bool qcm_298b_finite3(float3 x) {return all((asuint(x)&((uint3)(0x7f800000u)))!=((uint3)(0x7f800000u)));}


qcm_298b_edge qcm_298b_edge_make(float value, bool valid) { qcm_298b_edge result_struct = {value, valid}; return result_struct; }
qcm_298b_edge qcm_298b_base_edge(float height, uint4 r91) {
    // Original PS298B L1450..1479: packed file gain/bias, signed height,
    // fptosi/bitcast fit, and integer approximate reciprocal. The native
    // zero-gain branch yields -1; gain1/bias.5 was only a captured instance.
    precise float2 packed = float2(f16tof32((r91.w) & 65535u), f16tof32((r91.w) >> 16u)); precise float gain = packed.x; precise float bias = packed.y;
    if (gain==0.0) { return qcm_298b_edge_make(-1.0,true); }
    if (!qcm_298b_finite(height)||!qcm_298b_finite(gain)||!qcm_298b_finite(bias)
        ||height<0.0||height>1.0) { return qcm_298b_edge_make(-1.0,false); }
    precise float selected = select(gain<0.0, 1.0-height, height);
    precise float scaled_bias = bias*8327808.0;
    precise float fit = asfloat(0x4e7dfc4au)-scaled_bias;
    // Float-to-integer conversion outside this range has no portable native
    // meaning. Keep the numeric domain check, independently of instance values.
    if (!qcm_298b_finite(fit)||fit< -2147483648.0||fit>2147483520.0) {
        return qcm_298b_edge_make(-1.0,false);
    }
    precise float packed_scale = asfloat(int(fit)); precise float scaled = abs(gain)*packed_scale;
    if (!qcm_298b_finite(scaled)) { return qcm_298b_edge_make(-1.0,false); }
    precise float low = saturate(0.5-scaled); precise float high = saturate(scaled+0.5);
    precise float delta = selected-low; precise float window = high-low;
    if (!qcm_298b_finite(window)||window<0.0) { return qcm_298b_edge_make(-1.0,false); }
    precise float reciprocal = asfloat(2129859010-asint(window));
    precise float value = saturate(reciprocal*delta);
    return qcm_298b_edge_make(value,qcm_298b_finite(value));
}
qcm_298b_state qcm_298b_zero() {return qcm_298b_state_make(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);}
qcm_298b_state qcm_298b_local(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, uint4 r93) {
    // Native own1482 and1601..1622: weighted luminance, not maxCd MFP.
    precise float luminance = dot(local.rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float3 latent = ((float3)(0.0));
    if ((words.x&475136u)!=0u) {
        precise float3 normalized = ((float3)(1.0));
        if (luminance>0.00000011899999918796311) {normalized=saturate((1.0/luminance)*local.rgb);}
        precise float3 authored = qcm_map_layer_packed3(r93.y);
        latent=(normalized-authored)*qcm_map_layer_byte(r87.x,3u)+authored;
    }
    // Original1483..1486 extraAO byte2 coefficient is independent of normalAO.
    precise float extra = saturate((luminance*float((r86.z>>8u)&255u)+float(r86.z&255u))*0.003921568859368563);
    // Local flags16/17/18/exec17 are clear in every source-coupled active class.
    // These original zero branches do not erase the real latent RGB above.
    return qcm_298b_state_make(local.xy.x,local.xy.y,local.rgb.r,local.rgb.g,local.rgb.b,
        local.e.r,local.e.g,local.e.b,latent.r,latent.g,latent.b,0.0,0.0,0.0,
        local.s,1.0,local.g,local.o,0.0,0.0,0.0,0.0,extra,0.0,0.0,-1.0);
}
// Own PS298b L2183..2544: every arithmetic node, branch and Phi below
// comes from the complete native recurrence. Buffer/raw and CURRENT/PRIOR
// boundaries are explicit arguments. cb30.y is finite reference1: original
// flag9clear makes all actual E weights0, while ordered operations remain.
qcm_298b_state qcm_298b_blend(qcm_298b_state previous, qcm_298b_state current, uint4 words, uint ordinal, float weight, float height_edge) {
    uint v1640 = 0u;
    bool v1641 = false;
    uint v1642 = 0u;
    bool v1643 = false;
    uint v1644 = 0u;
    bool v1645 = false;
    uint v1646 = 0u;
    bool v1647 = false;
    uint v1648 = 0u;
    bool v1649 = false;
    bool v1650 = false;
    bool v1651 = false;
    uint v1652 = 0u;
    bool v1653 = false;
    bool v1654 = false;
    bool v1655 = false;
    uint v1656 = 0u;
    bool v1657 = false;
    bool v1658 = false;
    bool v1659 = false;
    uint v1660 = 0u;
    bool v1661 = false;
    uint v1662 = 0u;
    bool v1663 = false;
    uint v1664 = 0u;
    uint v1665 = 0u;
    uint v1666 = 0u;
    bool v1668 = false;
    float v1670 = 0.0;
    float v1671 = 0.0;
    bool v1672 = false;
    float v1674 = 0.0;
    float v1675 = 0.0;
    float v1676 = 0.0;
    float v1677 = 0.0;
    float v1678 = 0.0;
    float v1679 = 0.0;
    float v1680 = 0.0;
    float v1681 = 0.0;
    float v1682 = 0.0;
    float v1683 = 0.0;
    float v1684 = 0.0;
    float v1685 = 0.0;
    float v1686 = 0.0;
    float v1687 = 0.0;
    float v1688 = 0.0;
    float v1689 = 0.0;
    float v1690 = 0.0;
    float v1691 = 0.0;
    float v1692 = 0.0;
    float v1693 = 0.0;
    float v1694 = 0.0;
    float v1695 = 0.0;
    float v1696 = 0.0;
    float v1697 = 0.0;
    float v1698 = 0.0;
    float v1699 = 0.0;
    float v1700 = 0.0;
    float v1701 = 0.0;
    float v1702 = 0.0;
    float v1703 = 0.0;
    float v1704 = 0.0;
    bool v1706 = false;
    float v1708 = 0.0;
    float v1709 = 0.0;
    float v1710 = 0.0;
    float v1711 = 0.0;
    float v1712 = 0.0;
    float v1713 = 0.0;
    float v1714 = 0.0;
    float v1715 = 0.0;
    float v1716 = 0.0;
    float v1717 = 0.0;
    float v1718 = 0.0;
    float v1719 = 0.0;
    float v1722 = 0.0;
    float v1723 = 0.0;
    float v1724 = 0.0;
    float v1725 = 0.0;
    float v1726 = 0.0;
    float v1727 = 0.0;
    float v1728 = 0.0;
    float v1729 = 0.0;
    float v1730 = 0.0;
    float v1731 = 0.0;
    float v1732 = 0.0;
    float v1733 = 0.0;
    float v1734 = 0.0;
    float v1735 = 0.0;
    float v1736 = 0.0;
    bool v1738 = false;
    float v1740 = 0.0;
    float v1741 = 0.0;
    float v1742 = 0.0;
    float v1743 = 0.0;
    float v1744 = 0.0;
    float v1745 = 0.0;
    float v1746 = 0.0;
    float v1747 = 0.0;
    float v1748 = 0.0;
    float v1749 = 0.0;
    float v1750 = 0.0;
    float v1751 = 0.0;
    float v1752 = 0.0;
    float v1753 = 0.0;
    float v1754 = 0.0;
    float v1755 = 0.0;
    float v1756 = 0.0;
    float v1757 = 0.0;
    float v1758 = 0.0;
    float v1759 = 0.0;
    float v1760 = 0.0;
    float v1761 = 0.0;
    float v1762 = 0.0;
    float v1763 = 0.0;
    float v1764 = 0.0;
    float v1765 = 0.0;
    float v1766 = 0.0;
    float v1768 = 0.0;
    float v1769 = 0.0;
    float v1770 = 0.0;
    float v1771 = 0.0;
    float v1772 = 0.0;
    float v1773 = 0.0;
    float v1774 = 0.0;
    float v1775 = 0.0;
    float v1776 = 0.0;
    float v1777 = 0.0;
    float v1778 = 0.0;
    bool v1779 = false;
    float v1781 = 0.0;
    float v1782 = 0.0;
    float v1783 = 0.0;
    float v1784 = 0.0;
    float v1785 = 0.0;
    float v1786 = 0.0;
    bool v1787 = false;
    float v1789 = 0.0;
    float v1790 = 0.0;
    float v1791 = 0.0;
    float v1792 = 0.0;
    float v1793 = 0.0;
    float v1794 = 0.0;
    float v1795 = 0.0;
    float v1796 = 0.0;
    float v1797 = 0.0;
    float v1798 = 0.0;
    float v1799 = 0.0;
    float v1800 = 0.0;
    float v1801 = 0.0;
    float v1802 = 0.0;
    float v1803 = 0.0;
    float v1804 = 0.0;
    float v1805 = 0.0;
    float v1806 = 0.0;
    float v1807 = 0.0;
    float v1808 = 0.0;
    float v1809 = 0.0;
    float v1810 = 0.0;
    float v1811 = 0.0;
    float v1812 = 0.0;
    float v1813 = 0.0;
    float v1814 = 0.0;
    float v1815 = 0.0;
    float v1816 = 0.0;
    float v1817 = 0.0;
    float v1818 = 0.0;
    float v1819 = 0.0;
    float v1820 = 0.0;
    float v1821 = 0.0;
    float v1822 = 0.0;
    float v1823 = 0.0;
    float v1824 = 0.0;
    float v1825 = 0.0;
    float v1826 = 0.0;
    float v1827 = 0.0;
    bool v1829 = false;
    float v1831 = 0.0;
    float v1832 = 0.0;
    float v1833 = 0.0;
    float v1834 = 0.0;
    float v1835 = 0.0;
    float v1836 = 0.0;
    float v1837 = 0.0;
    float v1838 = 0.0;
    float v1839 = 0.0;
    float v1840 = 0.0;
    float v1841 = 0.0;
    float v1842 = 0.0;
    float v1843 = 0.0;
    float v1844 = 0.0;
    float v1845 = 0.0;
    float v1846 = 0.0;
    float v1847 = 0.0;
    float v1848 = 0.0;
    float v1849 = 0.0;
    float v1850 = 0.0;
    float v1851 = 0.0;
    float v1852 = 0.0;
    float v1853 = 0.0;
    float v1854 = 0.0;
    float v1855 = 0.0;
    float v1856 = 0.0;
    float v1857 = 0.0;
    float v1858 = 0.0;
    float v1859 = 0.0;
    float v1860 = 0.0;
    float v1861 = 0.0;
    float v1862 = 0.0;
    float v1863 = 0.0;
    float v1864 = 0.0;
    float v1865 = 0.0;
    float v1866 = 0.0;
    float v1867 = 0.0;
    float v1868 = 0.0;
    float v1869 = 0.0;
    float v1870 = 0.0;
    float v1871 = 0.0;
    float v1872 = 0.0;
    float v1873 = 0.0;
    float v1874 = 0.0;
    float v1875 = 0.0;
    float v1876 = 0.0;
    float v1877 = 0.0;
    float v1878 = 0.0;
    float v1879 = 0.0;
    bool v1881 = false;
    float v1883 = 0.0;
    float v1884 = 0.0;
    float v1885 = 0.0;
    float v1886 = 0.0;
    float v1887 = 0.0;
    float v1888 = 0.0;
    float v1889 = 0.0;
    float v1890 = 0.0;
    float v1891 = 0.0;
    float v1892 = 0.0;
    float v1893 = 0.0;
    float v1894 = 0.0;
    float v1895 = 0.0;
    float v1896 = 0.0;
    float v1897 = 0.0;
    float v1898 = 0.0;
    float v1899 = 0.0;
    float v1900 = 0.0;
    float v1901 = 0.0;
    float v1902 = 0.0;
    float v1903 = 0.0;
    float v1904 = 0.0;
    float v1905 = 0.0;
    float v1906 = 0.0;
    float v1907 = 0.0;
    float v1908 = 0.0;
    float v1909 = 0.0;
    float v1910 = 0.0;
    float v1911 = 0.0;
    float v1912 = 0.0;
    float v1914 = 0.0;
    float v1915 = 0.0;
    float v1916 = 0.0;
    float v1917 = 0.0;
    float v1918 = 0.0;
    float v1919 = 0.0;
    float v1920 = 0.0;
    float v1921 = 0.0;
    float v1922 = 0.0;
    float v1923 = 0.0;
    float v1924 = 0.0;
    float v1925 = 0.0;
    float v1926 = 0.0;
    float v1927 = 0.0;
    float v1928 = 0.0;
    float v1929 = 0.0;
    float v1930 = 0.0;
    float v1931 = 0.0;
    float v1932 = 0.0;
    float v1933 = 0.0;
    float v1934 = 0.0;
    float v1935 = 0.0;
    float v1936 = 0.0;
    float v1937 = 0.0;
    float v1938 = 0.0;
    float v1939 = 0.0;
    float v1940 = 0.0;
    uint next_block = 1623u;uint predecessor = 0u;
    while (true) {
        switch (next_block) {
        case 1623u: {
            v1640 = (words.x & 262144u); // native L2213 %1640
            v1641 = (v1640 != 0u); // native L2214 %1641
            v1642 = (words.x & 131072u); // native L2215 %1642
            v1643 = (v1642 != 0u); // native L2216 %1643
            v1644 = (words.x & 65536u); // native L2217 %1644
            v1645 = (v1644 != 0u); // native L2218 %1645
            v1646 = (words.x & 256u); // native L2219 %1646
            v1647 = (v1646 == 0u); // native L2220 %1647
            v1648 = (words.x & 134217728u); // native L2221 %1648
            v1649 = (v1648 != 0u); // native L2222 %1649
            v1650 = (v1647 != true); // native L2223 %1650
            v1651 = (v1649 && v1650); // native L2224 %1651
            v1652 = (words.x & 67108864u); // native L2225 %1652
            v1653 = (v1652 != 0u); // native L2226 %1653
            v1654 = (v1647 != true); // native L2227 %1654
            v1655 = (v1653 && v1654); // native L2228 %1655
            v1656 = (words.x & 33554432u); // native L2229 %1656
            v1657 = (v1656 != 0u); // native L2230 %1657
            v1658 = (v1647 != true); // native L2231 %1658
            v1659 = (v1657 && v1658); // native L2232 %1659
            v1660 = (words.x & 512u); // native L2233 %1660
            v1661 = (v1660 != 0u); // native L2234 %1661
            v1662 = (words.x & 128u); // native L2235 %1662
            v1663 = (v1662 != 0u); // native L2236 %1663
            v1664 = (words.x >> 2u); // native L2237 %1664
            v1665 = (v1664 & 3u); // native L2238 %1665
            v1666 = (words.x & 3u); // native L2239 %1666
            predecessor = 1623u;
            next_block = select((ordinal == 0u), 1913u, 1667u);
         break; }
        case 1667u: {
            v1668 = (v1666 == 3u); // native L2243 %1668
            predecessor = 1667u;
            next_block = select(v1668, 1767u, 1669u);
         break; }
        case 1669u: {
            v1670 = select(v1663, weight, 0.0); // native L2247 %1670
            v1671 = select(v1661, weight, 0.0); // native L2248 %1671
            v1672 = (v1666 == 0u); // native L2249 %1672
            predecessor = 1669u;
            next_block = select(v1672, 1673u, 1705u);
         break; }
        case 1673u: {
            v1674 = (current.Cd_r - previous.Cd_r); // native L2253 %1674
            v1675 = (current.Cd_g - previous.Cd_g); // native L2254 %1675
            v1676 = (current.Cd_b - previous.Cd_b); // native L2255 %1676
            v1677 = (v1670 * v1674); // native L2256 %1677
            v1678 = (v1670 * v1675); // native L2257 %1678
            v1679 = (v1670 * v1676); // native L2258 %1679
            v1680 = (v1677 + previous.Cd_r); // native L2259 %1680
            v1681 = (v1678 + previous.Cd_g); // native L2260 %1681
            v1682 = (v1679 + previous.Cd_b); // native L2261 %1682
            v1683 = (current.F0 - previous.F0); // native L2262 %1683
            v1684 = (v1670 * v1683); // native L2263 %1684
            v1685 = (v1684 + previous.F0); // native L2264 %1685
            v1686 = (current.E_r - previous.E_r); // native L2265 %1686
            v1687 = (current.E_g - previous.E_g); // native L2266 %1687
            v1688 = (current.E_b - previous.E_b); // native L2267 %1688
            v1689 = (v1671 * v1686); // native L2268 %1689
            v1690 = (v1671 * v1687); // native L2269 %1690
            v1691 = (v1671 * v1688); // native L2270 %1691
            v1692 = (v1689 + previous.E_r); // native L2271 %1692
            v1693 = (v1690 + previous.E_g); // native L2272 %1693
            v1694 = (v1691 + previous.E_b); // native L2273 %1694
            v1695 = (current.extra_AO - previous.extra_AO); // native L2274 %1695
            v1696 = (v1670 * v1695); // native L2275 %1696
            v1697 = (v1696 + previous.extra_AO); // native L2276 %1697
            v1698 = (weight * previous.aux0); // native L2277 %1698
            v1699 = (previous.aux0 - v1698); // native L2278 %1699
            v1700 = (weight * previous.aux1); // native L2279 %1700
            v1701 = (previous.aux1 - v1700); // native L2280 %1701
            v1702 = (current.execution_presence - previous.execution_presence); // native L2281 %1702
            v1703 = (v1670 * v1702); // native L2282 %1703
            v1704 = (v1703 + previous.execution_presence); // native L2283 %1704
            predecessor = 1673u;
            next_block = 1767u;
         break; }
        case 1705u: {
            v1706 = (v1666 == 1u); // native L2287 %1706
            predecessor = 1705u;
            next_block = select(v1706, 1707u, 1737u);
         break; }
        case 1707u: {
            v1708 = (current.Cd_r + -1.0); // native L2291 %1708
            v1709 = (current.Cd_g + -1.0); // native L2292 %1709
            v1710 = (current.Cd_b + -1.0); // native L2293 %1710
            v1711 = (v1670 * v1708); // native L2294 %1711
            v1712 = (v1670 * v1709); // native L2295 %1712
            v1713 = (v1670 * v1710); // native L2296 %1713
            v1714 = (v1711 + 1.0); // native L2297 %1714
            v1715 = (v1712 + 1.0); // native L2298 %1715
            v1716 = (v1713 + 1.0); // native L2299 %1716
            v1717 = (v1714 * previous.Cd_r); // native L2300 %1717
            v1718 = (v1715 * previous.Cd_g); // native L2301 %1718
            v1719 = (v1716 * previous.Cd_b); // native L2302 %1719
            v1722 = (1.0 * current.E_r); // native L2305 %1722
            v1723 = (1.0 * current.E_g); // native L2306 %1723
            v1724 = (1.0 * current.E_b); // native L2307 %1724
            v1725 = (v1722 + -1.0); // native L2308 %1725
            v1726 = (v1723 + -1.0); // native L2309 %1726
            v1727 = (v1724 + -1.0); // native L2310 %1727
            v1728 = (v1725 * v1671); // native L2311 %1728
            v1729 = (v1726 * v1671); // native L2312 %1729
            v1730 = (v1727 * v1671); // native L2313 %1730
            v1731 = (v1728 + 1.0); // native L2314 %1731
            v1732 = (v1729 + 1.0); // native L2315 %1732
            v1733 = (v1730 + 1.0); // native L2316 %1733
            v1734 = (v1731 * previous.E_r); // native L2317 %1734
            v1735 = (v1732 * previous.E_g); // native L2318 %1735
            v1736 = (v1733 * previous.E_b); // native L2319 %1736
            predecessor = 1707u;
            next_block = 1767u;
         break; }
        case 1737u: {
            v1738 = (v1666 == 2u); // native L2323 %1738
            predecessor = 1737u;
            next_block = select(v1738, 1739u, 1767u);
         break; }
        case 1739u: {
            v1740 = sqrt(current.Cd_r); // native L2327 %1740
            v1741 = sqrt(current.Cd_g); // native L2328 %1741
            v1742 = sqrt(current.Cd_b); // native L2329 %1742
            v1743 = (v1740 + -0.5); // native L2330 %1743
            v1744 = (v1741 + -0.5); // native L2331 %1744
            v1745 = (v1742 + -0.5); // native L2332 %1745
            v1746 = (v1743 * v1670); // native L2333 %1746
            v1747 = (v1744 * v1670); // native L2334 %1747
            v1748 = (v1745 * v1670); // native L2335 %1748
            v1749 = (v1746 + 0.5); // native L2336 %1749
            v1750 = (v1747 + 0.5); // native L2337 %1750
            v1751 = (v1748 + 0.5); // native L2338 %1751
            v1752 = (v1749 * 2.0); // native L2339 %1752
            v1753 = (1.0 - v1752); // native L2340 %1753
            v1754 = (v1753 * previous.Cd_r); // native L2341 %1754
            v1755 = (v1754 + v1752); // native L2342 %1755
            v1756 = (v1755 * previous.Cd_r); // native L2343 %1756
            v1757 = (v1750 * 2.0); // native L2344 %1757
            v1758 = (1.0 - v1757); // native L2345 %1758
            v1759 = (v1758 * previous.Cd_g); // native L2346 %1759
            v1760 = (v1759 + v1757); // native L2347 %1760
            v1761 = (v1760 * previous.Cd_g); // native L2348 %1761
            v1762 = (v1751 * 2.0); // native L2349 %1762
            v1763 = (1.0 - v1762); // native L2350 %1763
            v1764 = (v1763 * previous.Cd_b); // native L2351 %1764
            v1765 = (v1764 + v1762); // native L2352 %1765
            v1766 = (v1765 * previous.Cd_b); // native L2353 %1766
            predecessor = 1739u;
            next_block = 1767u;
         break; }
        case 1767u: {
            if (predecessor == 1667u) { v1768 = previous.Cd_r; }
            else if (predecessor == 1673u) { v1768 = v1680; }
            else if (predecessor == 1739u) { v1768 = v1756; }
            else if (predecessor == 1737u) { v1768 = previous.Cd_r; }
            else if (predecessor == 1707u) { v1768 = v1717; }
            if (predecessor == 1667u) { v1769 = previous.Cd_g; }
            else if (predecessor == 1673u) { v1769 = v1681; }
            else if (predecessor == 1739u) { v1769 = v1761; }
            else if (predecessor == 1737u) { v1769 = previous.Cd_g; }
            else if (predecessor == 1707u) { v1769 = v1718; }
            if (predecessor == 1667u) { v1770 = previous.Cd_b; }
            else if (predecessor == 1673u) { v1770 = v1682; }
            else if (predecessor == 1739u) { v1770 = v1766; }
            else if (predecessor == 1737u) { v1770 = previous.Cd_b; }
            else if (predecessor == 1707u) { v1770 = v1719; }
            if (predecessor == 1667u) { v1771 = previous.E_r; }
            else if (predecessor == 1673u) { v1771 = v1692; }
            else if (predecessor == 1739u) { v1771 = previous.E_r; }
            else if (predecessor == 1737u) { v1771 = previous.E_r; }
            else if (predecessor == 1707u) { v1771 = v1734; }
            if (predecessor == 1667u) { v1772 = previous.E_g; }
            else if (predecessor == 1673u) { v1772 = v1693; }
            else if (predecessor == 1739u) { v1772 = previous.E_g; }
            else if (predecessor == 1737u) { v1772 = previous.E_g; }
            else if (predecessor == 1707u) { v1772 = v1735; }
            if (predecessor == 1667u) { v1773 = previous.E_b; }
            else if (predecessor == 1673u) { v1773 = v1694; }
            else if (predecessor == 1739u) { v1773 = previous.E_b; }
            else if (predecessor == 1737u) { v1773 = previous.E_b; }
            else if (predecessor == 1707u) { v1773 = v1736; }
            if (predecessor == 1667u) { v1774 = previous.F0; }
            else if (predecessor == 1673u) { v1774 = v1685; }
            else if (predecessor == 1739u) { v1774 = previous.F0; }
            else if (predecessor == 1737u) { v1774 = previous.F0; }
            else if (predecessor == 1707u) { v1774 = previous.F0; }
            if (predecessor == 1667u) { v1775 = previous.execution_presence; }
            else if (predecessor == 1673u) { v1775 = v1704; }
            else if (predecessor == 1739u) { v1775 = previous.execution_presence; }
            else if (predecessor == 1737u) { v1775 = previous.execution_presence; }
            else if (predecessor == 1707u) { v1775 = previous.execution_presence; }
            if (predecessor == 1667u) { v1776 = previous.extra_AO; }
            else if (predecessor == 1673u) { v1776 = v1697; }
            else if (predecessor == 1739u) { v1776 = previous.extra_AO; }
            else if (predecessor == 1737u) { v1776 = previous.extra_AO; }
            else if (predecessor == 1707u) { v1776 = previous.extra_AO; }
            if (predecessor == 1667u) { v1777 = previous.aux0; }
            else if (predecessor == 1673u) { v1777 = v1699; }
            else if (predecessor == 1739u) { v1777 = previous.aux0; }
            else if (predecessor == 1737u) { v1777 = previous.aux0; }
            else if (predecessor == 1707u) { v1777 = previous.aux0; }
            if (predecessor == 1667u) { v1778 = previous.aux1; }
            else if (predecessor == 1673u) { v1778 = v1701; }
            else if (predecessor == 1739u) { v1778 = previous.aux1; }
            else if (predecessor == 1737u) { v1778 = previous.aux1; }
            else if (predecessor == 1707u) { v1778 = previous.aux1; }
            v1779 = (v1665 == 3u); // native L2368 %1779
            predecessor = 1767u;
            next_block = select(v1779, 1913u, 1780u);
         break; }
        case 1780u: {
            v1781 = select(v1659, weight, 0.0); // native L2372 %1781
            v1782 = select(v1655, weight, 0.0); // native L2373 %1782
            v1783 = select(v1651, weight, 0.0); // native L2374 %1783
            v1784 = select(v1645, weight, 0.0); // native L2375 %1784
            v1785 = select(v1643, weight, 0.0); // native L2376 %1785
            v1786 = select(v1641, weight, 0.0); // native L2377 %1786
            v1787 = (v1665 == 0u); // native L2378 %1787
            predecessor = 1780u;
            next_block = select(v1787, 1788u, 1828u);
         break; }
        case 1788u: {
            v1789 = (current.normal_x - previous.normal_x); // native L2382 %1789
            v1790 = (current.normal_y - previous.normal_y); // native L2383 %1790
            v1791 = (v1781 * v1789); // native L2384 %1791
            v1792 = (v1781 * v1790); // native L2385 %1792
            v1793 = (v1791 + previous.normal_x); // native L2386 %1793
            v1794 = (v1792 + previous.normal_y); // native L2387 %1794
            v1795 = (current.AO - previous.AO); // native L2388 %1795
            v1796 = (v1782 * v1795); // native L2389 %1796
            v1797 = (v1796 + previous.AO); // native L2390 %1797
            v1798 = (current.roughness - previous.roughness); // native L2391 %1798
            v1799 = (v1783 * v1798); // native L2392 %1799
            v1800 = (v1799 + previous.roughness); // native L2393 %1800
            v1801 = (current.MFP_r - previous.MFP_r); // native L2394 %1801
            v1802 = (current.MFP_g - previous.MFP_g); // native L2395 %1802
            v1803 = (current.MFP_b - previous.MFP_b); // native L2396 %1803
            v1804 = (v1784 * v1801); // native L2397 %1804
            v1805 = (v1784 * v1802); // native L2398 %1805
            v1806 = (v1784 * v1803); // native L2399 %1806
            v1807 = (v1804 + previous.MFP_r); // native L2400 %1807
            v1808 = (v1805 + previous.MFP_g); // native L2401 %1808
            v1809 = (v1806 + previous.MFP_b); // native L2402 %1809
            v1810 = (current.side_shape - previous.side_shape); // native L2403 %1810
            v1811 = (v1785 * v1810); // native L2404 %1811
            v1812 = (v1811 + previous.side_shape); // native L2405 %1812
            v1813 = (current.latent_side_r - previous.latent_side_r); // native L2406 %1813
            v1814 = (current.latent_side_g - previous.latent_side_g); // native L2407 %1814
            v1815 = (current.latent_side_b - previous.latent_side_b); // native L2408 %1815
            v1816 = (v1785 * v1813); // native L2409 %1816
            v1817 = (v1785 * v1814); // native L2410 %1817
            v1818 = (v1785 * v1815); // native L2411 %1818
            v1819 = (v1816 + previous.latent_side_r); // native L2412 %1819
            v1820 = (v1817 + previous.latent_side_g); // native L2413 %1820
            v1821 = (v1818 + previous.latent_side_b); // native L2414 %1821
            v1822 = (current.side_amount - previous.side_amount); // native L2415 %1822
            v1823 = (v1785 * v1822); // native L2416 %1823
            v1824 = (v1823 + previous.side_amount); // native L2417 %1824
            v1825 = (current.retro - previous.retro); // native L2418 %1825
            v1826 = (v1786 * v1825); // native L2419 %1826
            v1827 = (v1826 + previous.retro); // native L2420 %1827
            predecessor = 1788u;
            next_block = 1913u;
         break; }
        case 1828u: {
            v1829 = (v1665 == 1u); // native L2424 %1829
            predecessor = 1828u;
            next_block = select(v1829, 1830u, 1880u);
         break; }
        case 1830u: {
            v1831 = (v1781 * current.normal_x); // native L2428 %1831
            v1832 = (v1781 * current.normal_y); // native L2429 %1832
            v1833 = (v1831 + previous.normal_x); // native L2430 %1833
            v1834 = (v1832 + previous.normal_y); // native L2431 %1834
            v1835 = min(previous.AO, current.AO); // native L2432 %1835
            v1836 = (v1835 - previous.AO); // native L2433 %1836
            v1837 = (v1836 * v1782); // native L2434 %1837
            v1838 = (v1837 + previous.AO); // native L2435 %1838
            v1839 = (current.roughness + previous.roughness); // native L2436 %1839
            v1840 = (v1839 * asfloat(0x3f99bfd7u)); // native L2437 %1840
            v1841 = (previous.roughness * previous.roughness); // native L2438 %1841
            v1842 = (current.roughness * current.roughness); // native L2439 %1842
            v1843 = (v1842 + v1841); // native L2440 %1843
            v1844 = (v1843 * asfloat(0x3f28a958u)); // native L2441 %1844
            v1845 = (current.roughness * previous.roughness); // native L2442 %1845
            v1846 = (v1845 * asfloat(0x3e60fc2fu)); // native L2443 %1846
            v1847 = (asfloat(0xbf09b1b8u) - v1846); // native L2444 %1847
            v1848 = (v1847 + v1840); // native L2445 %1848
            v1849 = (v1848 - v1844); // native L2446 %1849
            v1850 = (v1839 * asfloat(0x3dd37868u)); // native L2447 %1850
            v1851 = (v1843 * asfloat(0x3e821944u)); // native L2448 %1851
            v1852 = (v1845 * asfloat(0x3f788840u)); // native L2449 %1852
            v1853 = (1.0 - v1852); // native L2450 %1853
            v1854 = (v1853 - v1850); // native L2451 %1854
            v1855 = (v1854 + v1851); // native L2452 %1855
            v1856 = (v1849 / v1855); // native L2453 %1856
            v1857 = saturate(v1856); // native L2454 %1857
            v1858 = (v1857 - previous.roughness); // native L2455 %1858
            v1859 = (v1858 * v1783); // native L2456 %1859
            v1860 = (v1859 + previous.roughness); // native L2457 %1860
            v1861 = (v1784 * current.MFP_r); // native L2458 %1861
            v1862 = (v1784 * current.MFP_g); // native L2459 %1862
            v1863 = (v1784 * current.MFP_b); // native L2460 %1863
            v1864 = (v1861 + previous.MFP_r); // native L2461 %1864
            v1865 = (v1862 + previous.MFP_g); // native L2462 %1865
            v1866 = (v1863 + previous.MFP_b); // native L2463 %1866
            v1867 = (current.side_shape - previous.side_shape); // native L2464 %1867
            v1868 = (v1785 * v1867); // native L2465 %1868
            v1869 = (v1868 + previous.side_shape); // native L2466 %1869
            v1870 = (v1785 * current.latent_side_r); // native L2467 %1870
            v1871 = (v1785 * current.latent_side_g); // native L2468 %1871
            v1872 = (v1785 * current.latent_side_b); // native L2469 %1872
            v1873 = (v1870 + previous.latent_side_r); // native L2470 %1873
            v1874 = (v1871 + previous.latent_side_g); // native L2471 %1874
            v1875 = (v1872 + previous.latent_side_b); // native L2472 %1875
            v1876 = (v1785 * current.side_amount); // native L2473 %1876
            v1877 = (v1876 + previous.side_amount); // native L2474 %1877
            v1878 = (v1786 * current.retro); // native L2475 %1878
            v1879 = (v1878 + previous.retro); // native L2476 %1879
            predecessor = 1830u;
            next_block = 1913u;
         break; }
        case 1880u: {
            v1881 = (v1665 == 2u); // native L2480 %1881
            predecessor = 1880u;
            next_block = select(v1881, 1882u, 1913u);
         break; }
        case 1882u: {
            v1883 = (v1781 * current.normal_x); // native L2484 %1883
            v1884 = (v1781 * current.normal_y); // native L2485 %1884
            v1885 = (v1883 + previous.normal_x); // native L2486 %1885
            v1886 = (v1884 + previous.normal_y); // native L2487 %1886
            v1887 = min(previous.AO, current.AO); // native L2488 %1887
            v1888 = (v1887 - previous.AO); // native L2489 %1888
            v1889 = (v1888 * v1782); // native L2490 %1889
            v1890 = (v1889 + previous.AO); // native L2491 %1890
            v1891 = (current.roughness - previous.roughness); // native L2492 %1891
            v1892 = (v1783 * v1891); // native L2493 %1892
            v1893 = (v1892 + previous.roughness); // native L2494 %1893
            v1894 = (v1784 * current.MFP_r); // native L2495 %1894
            v1895 = (v1784 * current.MFP_g); // native L2496 %1895
            v1896 = (v1784 * current.MFP_b); // native L2497 %1896
            v1897 = (v1894 + previous.MFP_r); // native L2498 %1897
            v1898 = (v1895 + previous.MFP_g); // native L2499 %1898
            v1899 = (v1896 + previous.MFP_b); // native L2500 %1899
            v1900 = (current.side_shape - previous.side_shape); // native L2501 %1900
            v1901 = (v1785 * v1900); // native L2502 %1901
            v1902 = (v1901 + previous.side_shape); // native L2503 %1902
            v1903 = (v1785 * current.latent_side_r); // native L2504 %1903
            v1904 = (v1785 * current.latent_side_g); // native L2505 %1904
            v1905 = (v1785 * current.latent_side_b); // native L2506 %1905
            v1906 = (v1903 + previous.latent_side_r); // native L2507 %1906
            v1907 = (v1904 + previous.latent_side_g); // native L2508 %1907
            v1908 = (v1905 + previous.latent_side_b); // native L2509 %1908
            v1909 = (v1785 * current.side_amount); // native L2510 %1909
            v1910 = (v1909 + previous.side_amount); // native L2511 %1910
            v1911 = (v1786 * current.retro); // native L2512 %1911
            v1912 = (v1911 + previous.retro); // native L2513 %1912
            predecessor = 1882u;
            next_block = 1913u;
         break; }
        case 1913u: {
            if (predecessor == 1767u) { v1914 = previous.normal_x; }
            else if (predecessor == 1882u) { v1914 = v1885; }
            else if (predecessor == 1880u) { v1914 = previous.normal_x; }
            else if (predecessor == 1830u) { v1914 = v1833; }
            else if (predecessor == 1788u) { v1914 = v1793; }
            else if (predecessor == 1623u) { v1914 = current.normal_x; }
            if (predecessor == 1767u) { v1915 = previous.normal_y; }
            else if (predecessor == 1882u) { v1915 = v1886; }
            else if (predecessor == 1880u) { v1915 = previous.normal_y; }
            else if (predecessor == 1830u) { v1915 = v1834; }
            else if (predecessor == 1788u) { v1915 = v1794; }
            else if (predecessor == 1623u) { v1915 = current.normal_y; }
            if (predecessor == 1767u) { v1916 = v1768; }
            else if (predecessor == 1882u) { v1916 = v1768; }
            else if (predecessor == 1880u) { v1916 = v1768; }
            else if (predecessor == 1830u) { v1916 = v1768; }
            else if (predecessor == 1788u) { v1916 = v1768; }
            else if (predecessor == 1623u) { v1916 = current.Cd_r; }
            if (predecessor == 1767u) { v1917 = v1769; }
            else if (predecessor == 1882u) { v1917 = v1769; }
            else if (predecessor == 1880u) { v1917 = v1769; }
            else if (predecessor == 1830u) { v1917 = v1769; }
            else if (predecessor == 1788u) { v1917 = v1769; }
            else if (predecessor == 1623u) { v1917 = current.Cd_g; }
            if (predecessor == 1767u) { v1918 = v1770; }
            else if (predecessor == 1882u) { v1918 = v1770; }
            else if (predecessor == 1880u) { v1918 = v1770; }
            else if (predecessor == 1830u) { v1918 = v1770; }
            else if (predecessor == 1788u) { v1918 = v1770; }
            else if (predecessor == 1623u) { v1918 = current.Cd_b; }
            if (predecessor == 1767u) { v1919 = v1771; }
            else if (predecessor == 1882u) { v1919 = v1771; }
            else if (predecessor == 1880u) { v1919 = v1771; }
            else if (predecessor == 1830u) { v1919 = v1771; }
            else if (predecessor == 1788u) { v1919 = v1771; }
            else if (predecessor == 1623u) { v1919 = current.E_r; }
            if (predecessor == 1767u) { v1920 = v1772; }
            else if (predecessor == 1882u) { v1920 = v1772; }
            else if (predecessor == 1880u) { v1920 = v1772; }
            else if (predecessor == 1830u) { v1920 = v1772; }
            else if (predecessor == 1788u) { v1920 = v1772; }
            else if (predecessor == 1623u) { v1920 = current.E_g; }
            if (predecessor == 1767u) { v1921 = v1773; }
            else if (predecessor == 1882u) { v1921 = v1773; }
            else if (predecessor == 1880u) { v1921 = v1773; }
            else if (predecessor == 1830u) { v1921 = v1773; }
            else if (predecessor == 1788u) { v1921 = v1773; }
            else if (predecessor == 1623u) { v1921 = current.E_b; }
            if (predecessor == 1767u) { v1922 = previous.latent_side_r; }
            else if (predecessor == 1882u) { v1922 = v1906; }
            else if (predecessor == 1880u) { v1922 = previous.latent_side_r; }
            else if (predecessor == 1830u) { v1922 = v1873; }
            else if (predecessor == 1788u) { v1922 = v1819; }
            else if (predecessor == 1623u) { v1922 = current.latent_side_r; }
            if (predecessor == 1767u) { v1923 = previous.latent_side_g; }
            else if (predecessor == 1882u) { v1923 = v1907; }
            else if (predecessor == 1880u) { v1923 = previous.latent_side_g; }
            else if (predecessor == 1830u) { v1923 = v1874; }
            else if (predecessor == 1788u) { v1923 = v1820; }
            else if (predecessor == 1623u) { v1923 = current.latent_side_g; }
            if (predecessor == 1767u) { v1924 = previous.latent_side_b; }
            else if (predecessor == 1882u) { v1924 = v1908; }
            else if (predecessor == 1880u) { v1924 = previous.latent_side_b; }
            else if (predecessor == 1830u) { v1924 = v1875; }
            else if (predecessor == 1788u) { v1924 = v1821; }
            else if (predecessor == 1623u) { v1924 = current.latent_side_b; }
            if (predecessor == 1767u) { v1925 = previous.MFP_r; }
            else if (predecessor == 1882u) { v1925 = v1897; }
            else if (predecessor == 1880u) { v1925 = previous.MFP_r; }
            else if (predecessor == 1830u) { v1925 = v1864; }
            else if (predecessor == 1788u) { v1925 = v1807; }
            else if (predecessor == 1623u) { v1925 = current.MFP_r; }
            if (predecessor == 1767u) { v1926 = previous.MFP_g; }
            else if (predecessor == 1882u) { v1926 = v1898; }
            else if (predecessor == 1880u) { v1926 = previous.MFP_g; }
            else if (predecessor == 1830u) { v1926 = v1865; }
            else if (predecessor == 1788u) { v1926 = v1808; }
            else if (predecessor == 1623u) { v1926 = current.MFP_g; }
            if (predecessor == 1767u) { v1927 = previous.MFP_b; }
            else if (predecessor == 1882u) { v1927 = v1899; }
            else if (predecessor == 1880u) { v1927 = previous.MFP_b; }
            else if (predecessor == 1830u) { v1927 = v1866; }
            else if (predecessor == 1788u) { v1927 = v1809; }
            else if (predecessor == 1623u) { v1927 = current.MFP_b; }
            if (predecessor == 1767u) { v1928 = v1774; }
            else if (predecessor == 1882u) { v1928 = v1774; }
            else if (predecessor == 1880u) { v1928 = v1774; }
            else if (predecessor == 1830u) { v1928 = v1774; }
            else if (predecessor == 1788u) { v1928 = v1774; }
            else if (predecessor == 1623u) { v1928 = current.F0; }
            if (predecessor == 1767u) { v1929 = previous.base_weight; }
            else if (predecessor == 1882u) { v1929 = previous.base_weight; }
            else if (predecessor == 1880u) { v1929 = previous.base_weight; }
            else if (predecessor == 1830u) { v1929 = previous.base_weight; }
            else if (predecessor == 1788u) { v1929 = previous.base_weight; }
            else if (predecessor == 1623u) { v1929 = 1.0; }
            if (predecessor == 1767u) { v1930 = previous.roughness; }
            else if (predecessor == 1882u) { v1930 = v1893; }
            else if (predecessor == 1880u) { v1930 = previous.roughness; }
            else if (predecessor == 1830u) { v1930 = v1860; }
            else if (predecessor == 1788u) { v1930 = v1800; }
            else if (predecessor == 1623u) { v1930 = current.roughness; }
            if (predecessor == 1767u) { v1931 = previous.AO; }
            else if (predecessor == 1882u) { v1931 = v1890; }
            else if (predecessor == 1880u) { v1931 = previous.AO; }
            else if (predecessor == 1830u) { v1931 = v1838; }
            else if (predecessor == 1788u) { v1931 = v1797; }
            else if (predecessor == 1623u) { v1931 = current.AO; }
            if (predecessor == 1767u) { v1932 = previous.side_shape; }
            else if (predecessor == 1882u) { v1932 = v1902; }
            else if (predecessor == 1880u) { v1932 = previous.side_shape; }
            else if (predecessor == 1830u) { v1932 = v1869; }
            else if (predecessor == 1788u) { v1932 = v1812; }
            else if (predecessor == 1623u) { v1932 = current.side_shape; }
            if (predecessor == 1767u) { v1933 = previous.side_amount; }
            else if (predecessor == 1882u) { v1933 = v1910; }
            else if (predecessor == 1880u) { v1933 = previous.side_amount; }
            else if (predecessor == 1830u) { v1933 = v1877; }
            else if (predecessor == 1788u) { v1933 = v1824; }
            else if (predecessor == 1623u) { v1933 = current.side_amount; }
            if (predecessor == 1767u) { v1934 = v1775; }
            else if (predecessor == 1882u) { v1934 = v1775; }
            else if (predecessor == 1880u) { v1934 = v1775; }
            else if (predecessor == 1830u) { v1934 = v1775; }
            else if (predecessor == 1788u) { v1934 = v1775; }
            else if (predecessor == 1623u) { v1934 = current.execution_presence; }
            if (predecessor == 1767u) { v1935 = previous.retro; }
            else if (predecessor == 1882u) { v1935 = v1912; }
            else if (predecessor == 1880u) { v1935 = previous.retro; }
            else if (predecessor == 1830u) { v1935 = v1879; }
            else if (predecessor == 1788u) { v1935 = v1827; }
            else if (predecessor == 1623u) { v1935 = current.retro; }
            if (predecessor == 1767u) { v1936 = v1776; }
            else if (predecessor == 1882u) { v1936 = v1776; }
            else if (predecessor == 1880u) { v1936 = v1776; }
            else if (predecessor == 1830u) { v1936 = v1776; }
            else if (predecessor == 1788u) { v1936 = v1776; }
            else if (predecessor == 1623u) { v1936 = current.extra_AO; }
            if (predecessor == 1767u) { v1937 = v1777; }
            else if (predecessor == 1882u) { v1937 = v1777; }
            else if (predecessor == 1880u) { v1937 = v1777; }
            else if (predecessor == 1830u) { v1937 = v1777; }
            else if (predecessor == 1788u) { v1937 = v1777; }
            else if (predecessor == 1623u) { v1937 = 0.0; }
            if (predecessor == 1767u) { v1938 = v1778; }
            else if (predecessor == 1882u) { v1938 = v1778; }
            else if (predecessor == 1880u) { v1938 = v1778; }
            else if (predecessor == 1830u) { v1938 = v1778; }
            else if (predecessor == 1788u) { v1938 = v1778; }
            else if (predecessor == 1623u) { v1938 = 0.0; }
            v1939 = select((ordinal == 0u), -1.0, previous.edge); // native L2542 %1939
            v1940 = max(v1939, height_edge); // native L2543 %1940
            return qcm_298b_state_make(v1914, v1915, v1916, v1917, v1918, v1919, v1920, v1921, v1922, v1923, v1924, v1925, v1926, v1927, v1928, v1929, v1930, v1931, v1932, v1933, v1934, v1935, v1936, v1937, v1938, v1940);
        }
        default: { return previous; }
        }
    }
    // Explicit value return required by the shader validator after the loop.
    // The original bounded CFG returns inside its terminal/default blocks.
    return previous;
}

SurfaceLitAttributes qcm_298b_attributes(Surface s, qcm_298b_state a) {
    precise float3 rgb = float3(a.Cd_r, a.Cd_g, a.Cd_b);
    precise float2 xy = float2(a.normal_x, a.normal_y);
    precise float z = 1.0-0.6000000238418579*dot(xy,xy);
    precise float3 normal = qcm_map_layer_world_normal(s,xy,z,1u,params.constant_registers[8]);
    // Own post3007..3020: vector F0, separate from diffuse coefficient.
    precise float metal = saturate(a.F0-0.10000000149011612)*1.1111111640930176;
    precise float3 original_f0 = saturate(metal*rgb+((float3)(min(a.F0,0.10000000149011612))));
    SurfaceLitSide side = SurfaceLitSide_make(float3(a.latent_side_r, a.latent_side_g, a.latent_side_b),
        a.side_shape,a.side_amount,a.execution_presence,a.retro,true);
    return SurfaceLitAttributes_make(rgb,a.F0,a.roughness,normal,true,a.AO,float3(a.E_r, a.E_g, a.E_b),
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),
        ((float4)(0.0)),float4(original_f0, 1.0),side);
}
SurfaceLitAttributes qcm_298b_invalid(Surface s) {
    return SurfaceLitAttributes_make(float3(1.0, 0.0, 1.0),0.04,0.5,s.world_normal,true,1.0,
        ((float3)(0.0)),1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),
        ((float3)(0.0)),((float4)(0.0)),((float4)(0.0)),surface_lit_side_defaults());
}

// Explicit finite preview domain guard, not a native robust-FP claim.
bool qcm_298b_state_finite(qcm_298b_state a) {return qcm_298b_finite(a.normal_x) && qcm_298b_finite(a.normal_y) && qcm_298b_finite(a.Cd_r) && qcm_298b_finite(a.Cd_g) && qcm_298b_finite(a.Cd_b) && qcm_298b_finite(a.E_r) && qcm_298b_finite(a.E_g) && qcm_298b_finite(a.E_b) && qcm_298b_finite(a.latent_side_r) && qcm_298b_finite(a.latent_side_g) && qcm_298b_finite(a.latent_side_b) && qcm_298b_finite(a.MFP_r) && qcm_298b_finite(a.MFP_g) && qcm_298b_finite(a.MFP_b) && qcm_298b_finite(a.F0) && qcm_298b_finite(a.base_weight) && qcm_298b_finite(a.roughness) && qcm_298b_finite(a.AO) && qcm_298b_finite(a.side_shape) && qcm_298b_finite(a.side_amount) && qcm_298b_finite(a.execution_presence) && qcm_298b_finite(a.retro) && qcm_298b_finite(a.extra_AO) && qcm_298b_finite(a.aux0) && qcm_298b_finite(a.aux1) && qcm_298b_finite(a.edge);}